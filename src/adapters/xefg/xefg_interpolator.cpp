#include "adapters/xefg/xefg_interpolator.h"

#include "adapters/xefg/ngx_parameters.h"
#include "adapters/xefg/reporte.h"

#include "FrameGenerator.h"
#include "Util.h"

#include <filesystem>

namespace {

static_assert(kMaxGenerated <= FrameGenerator::MaxFrames);

// dlssg-to-xefg guarda cosas para todo el proceso: se limpian con el último que quede.
std::mutex usersMutex;
int users = 0;

// <OptiScaler>\custom\mgpu-xefg\ffx_fg\mgpu-xefg.dll -> <OptiScaler>\libxess_fg.dll, la que trae OptiScaler.
// Junto al plugin no puede ir: OptiScaler carga la primera DLL de esa carpeta, y tomaría la de Intel.
// Una vez cargada, XeFG::Load la encuentra. Si no está, busca la que haya cargado el juego.
void loadFromOptiScaler() {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&loadFromOptiScaler), &self);
    wchar_t path[MAX_PATH]{};
    if (!GetModuleFileNameW(self, path, MAX_PATH)) return;
    const std::filesystem::path plugin(path);
    const auto dll = plugin.parent_path().parent_path().parent_path().parent_path() / L"libxess_fg.dll";
    LoadLibraryExW(dll.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
}

class XefgInterpolator final : public Interpolator {
public:
    explicit XefgInterpolator(ID3D12Device* device) {
        loadFromOptiScaler();
        if (!XeFG::Load()) throw HrError(HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND), "falta libxess_fg.dll en la carpeta de OptiScaler, o es una versión no compatible");
        std::lock_guard lock(usersMutex);
        generator_ = std::make_unique<FrameGenerator>(device);
        ++users;
    }

    // Quien lo destruye ya esperó a la GPU.
    ~XefgInterpolator() override {
        std::lock_guard lock(usersMutex);
        SpeedTest::Gone(generator_.get());
        generator_.reset();
        if (--users) return;
        // El mismo cierre que hace dlssg-to-xefg (Exports.cpp, Shutdown).
        SpeedTest::Shutdown();
        NetworkPort::Shutdown();
        DeferredDestroy::Collect(true);
        NetworkPort::DropReleased();
        WaveMatrix::DropReleased();
    }

    void record(ID3D12GraphicsCommandList* list, const FrameImages& i, const FrameInputs& in, bool follows, unsigned index, unsigned count) override {
        ID3D12Resource* const output = i.generated[index].Get();
        setParameters(i, in, follows);
        parameters_.Set("DLSSG.OutputInterpolated", output);
        parameters_.Set("DLSSG.MultiFrameCount", count);
        parameters_.Set("DLSSG.MultiFrameIndex", index + 1);
        // Los estados que dlssg-to-xefg espera (FrameGenerator.cpp).
        constexpr auto kRead = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
        constexpr auto kInput = D3D12_RESOURCE_STATE_COPY_DEST;
        constexpr auto kOutput = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
        constexpr auto kRest = D3D12_RESOURCE_STATE_COMMON;
        const D3D12_RESOURCE_BARRIER before[] = {transition(i.real.Get(), kRest, kRead), transition(i.depth.Get(), kRest, kInput),
                                                 transition(i.motion.Get(), kRest, kInput), transition(output, kRest, kOutput)};
        list->ResourceBarrier(4, before);
        {
            const std::shared_lock evaluating(DeferredDestroy::destroying);
            DeferredDestroy::Collect();
            generator_->Evaluate(list, parameters_);
        }
        const D3D12_RESOURCE_BARRIER after[] = {transition(i.real.Get(), kRead, kRest), transition(i.depth.Get(), kInput, kRest),
                                                transition(i.motion.Get(), kInput, kRest), transition(output, kOutput, kRest)};
        list->ResourceBarrier(4, after);
    }
    // Un fallo puede ser del ajuste que eligió el usuario: no es definitivo, dlssg-to-xefg reintenta al cambiarlo.
    // Evaluate informa del frame completo en la última imagen; antes, lo que cuenta es del frame anterior.
    bool succeeded() const override { return !lastWasRepeated(); }

private:
    void setParameters(const FrameImages& i, const FrameInputs& in, bool follows) {
        NgxParameters& p = parameters_;
        p.Set("DLSSG.Backbuffer", i.real.Get());
        p.Set("DLSSG.Depth", i.depth.Get());
        p.Set("DLSSG.MVecs", i.motion.Get());
        // Los datos ocupan la esquina de sus texturas.
        p.Set("DLSSG.DepthSubrectWidth", in.depth.width);
        p.Set("DLSSG.DepthSubrectHeight", in.depth.height);
        p.Set("DLSSG.MVecsSubrectWidth", in.motion.width);
        p.Set("DLSSG.MVecsSubrectHeight", in.motion.height);
        p.Set("DLSSG.MvecScaleX", in.motionScaleX);
        p.Set("DLSSG.MvecScaleY", in.motionScaleY);
        p.Set("DLSSG.JitterOffsetX", in.jitterX);
        p.Set("DLSSG.JitterOffsetY", in.jitterY);
        p.Set("DLSSG.DepthInverted", in.depthInverted ? 1u : 0u);
        p.Set("DLSSG.MvecJittered", in.motionJittered ? 1u : 0u);
        p.Set("DLSSG.CameraNear", in.cameraNear);
        p.Set("DLSSG.CameraFar", in.cameraFar);
        p.Set("DLSSG.CameraFOV", in.cameraFov);
        setVector("DLSSG.CameraPosX", "DLSSG.CameraPosY", "DLSSG.CameraPosZ", in.position);
        setVector("DLSSG.CameraUpX", "DLSSG.CameraUpY", "DLSSG.CameraUpZ", in.up);
        setVector("DLSSG.CameraRightX", "DLSSG.CameraRightY", "DLSSG.CameraRightZ", in.right);
        setVector("DLSSG.CameraFwdX", "DLSSG.CameraFwdY", "DLSSG.CameraFwdZ", in.forward);  // en cero no busca cortes de escena
        p.Set("DLSSG.Reset", follows ? 0u : 1u);
    }
    void setVector(const char* x, const char* y, const char* z, const Vector3& v) {
        parameters_.Set(x, v.x);
        parameters_.Set(y, v.y);
        parameters_.Set(z, v.z);
    }

    std::unique_ptr<FrameGenerator> generator_;
    NgxParameters parameters_;
};

}  // namespace

std::unique_ptr<Interpolator> createXefg(ID3D12Device* device) { return std::make_unique<XefgInterpolator>(device); }
