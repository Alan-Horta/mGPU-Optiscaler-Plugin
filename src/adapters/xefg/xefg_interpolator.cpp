#include "adapters/xefg/xefg_interpolator.h"

#include "adapters/xefg/hudless.h"

#include "adapters/xefg/ngx_parameters.h"
#include "adapters/xefg/reporte.h"
#include "common/log.h"

#include "FrameGenerator.h"
#include "RealVendor.h"
#include "Settings.h"
#include "Util.h"
#include "WaveMatrix.h"

#include <filesystem>

namespace {

static_assert(kMaxGenerated <= FrameGenerator::MaxFrames);

// dlssg-to-xefg guarda cosas para todo el proceso: se limpian con el último que quede.
std::mutex usersMutex;
int users = 0;

// <OptiScaler>\custom\mgpu-xefg\ffx_fg\mgpu-xefg.dll -> <OptiScaler>\libxess_fg.dll, la que trae OptiScaler.
// Junto al plugin no puede ir: OptiScaler carga la primera DLL de esa carpeta, y tomaría la de Intel.
// Una vez cargada, XeFG::Load la encuentra. Si no está, busca la que haya cargado el juego.
// Devuelve dónde la buscó.
std::string loadFromOptiScaler() {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&loadFromOptiScaler), &self);
    wchar_t path[MAX_PATH]{};
    if (!GetModuleFileNameW(self, path, MAX_PATH)) return "OptiScaler's folder";
    const std::filesystem::path plugin(path);
    const auto dll = plugin.parent_path().parent_path().parent_path().parent_path() / L"libxess_fg.dll";
    const std::u8string text = dll.u8string();
    const std::string shown(text.begin(), text.end());
    if (!LoadLibraryExW(dll.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH)) {
        const DWORD error = GetLastError();
        logLine("%s isn't there or doesn't load (error %lu); trying one the game may have loaded", shown.c_str(), error);
    }
    return shown;
}

// En RDNA2, dlssg-to-xefg usa ondas de 32. Con 64, la RX 6600 tarda 0.95 ms menos y la imagen sale idéntica. En las demás
// GPUs no se midió y se queda lo suyo. La variable es su forma de elegirlo; si ya la puso el usuario, manda la de él.
void preferWideWaves(ID3D12Device* device) {
    const std::uint32_t ids = RealVendor::PciIds(device);
    if (ids >> 16 != 0x1002 || !WaveMatrix::IsRdna2(ids & 0xFFFF) || Settings::Variable("DOT_WAVE")) return;
    SetEnvironmentVariableA("DLSSG_TO_XEFG_DOT_WAVE", "64");
}

class XefgInterpolator final : public Interpolator {
public:
    explicit XefgInterpolator(ID3D12Device* device) {
        const std::string expected = loadFromOptiScaler();
        if (!XeFG::Load()) throw HrError(HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND), "no usable libxess_fg.dll. The one that comes with OptiScaler should be at " + expected);
        preferWideWaves(device);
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

    void record(ID3D12GraphicsCommandList* list, const FrameImages& i, const FrameInputs& in, bool follows, unsigned index, Generation what) override {
        ID3D12Resource* const output = i.generated[index].Get();
        setParameters(i, in, follows);
        parameters_.Set("DLSSG.OutputInterpolated", output);
        parameters_.Set("DLSSG.MultiFrameCount", what.count);
        parameters_.Set("DLSSG.MultiFrameIndex", index + 1);
        // El frame anterior está en 0 y este en 1: pasado el 1 XeFG adivina. Con 0, el lugar que toca entre los dos.
        parameters_.Set("FrameInterpolation.InterpolationTime",
                        what.ahead ? 1 + static_cast<float>(index + 1) / static_cast<float>(what.count + 1) : 0.0f);
        // Los estados que dlssg-to-xefg espera (FrameGenerator.cpp).
        constexpr auto kRead = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
        constexpr auto kInput = D3D12_RESOURCE_STATE_COPY_DEST;
        constexpr auto kOutput = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
        constexpr auto kRest = D3D12_RESOURCE_STATE_COMMON;
        const D3D12_RESOURCE_BARRIER before[] = {transition(i.real.Get(), kRest, kRead), transition(i.depth.Get(), kRest, kInput),
                                                 transition(i.motion.Get(), kRest, kInput), transition(output, kRest, kOutput)};
        list->ResourceBarrier(4, before);
        ID3D12Resource* const hudless = in.separateUi ? i.hudless.Get() : nullptr;
        parameters_.Set("DLSSG.HUDLess", hudless);
        if (in.separateUi && index == 0) hudlessArrived(hudless && in.hudless);
        const auto hudlessIn = transition(hudless, kRest, kInput), hudlessOut = transition(hudless, kInput, kRest);
        if (hudless) list->ResourceBarrier(1, &hudlessIn);
        {
            const std::shared_lock evaluating(DeferredDestroy::destroying);
            DeferredDestroy::Collect();
            reducedUNet = reductionFor(networkDetail(), index, what.count);
            generator_->Evaluate(list, parameters_);
        }
        const D3D12_RESOURCE_BARRIER after[] = {transition(i.real.Get(), kRead, kRest), transition(i.depth.Get(), kInput, kRest),
                                                transition(i.motion.Get(), kInput, kRest), transition(output, kOutput, kRest)};
        list->ResourceBarrier(4, after);
        if (hudless) list->ResourceBarrier(1, &hudlessOut);
    }
    unsigned maxGenerated() const override { return kMaxGenerated; }
    // Sin elegir el momento saldrían imágenes de antes del real, después de él.
    bool canGoAhead() const override { return XeFG::SupportsTime(); }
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

std::atomic<NetworkDetail>& networkDetail() {
    static std::atomic<NetworkDetail> detail = NetworkDetail::Full;
    return detail;
}

std::unique_ptr<Interpolator> createXefg(ID3D12Device* device) { return std::make_unique<XefgInterpolator>(device); }
