#include "adapters/ngx/helix_interpolator.h"

#include "adapters/ngx/helix_library.h"
#include "adapters/ngx/ngx_parameters.h"
#include "adapters/xefg/hudless.h"
#include "common/clock.h"
#include "common/log.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <format>
#include <mutex>

namespace {

void must(NGXResult code, const char* what) {
    if (code != NGX_SUCCESS) throw HrError(E_FAIL, std::format("HelixSR: {} failed (NGX error {:08X})", what, code));
}

// Una llamada a la vez: puede haber dos salidas un momento, y no se sabe si su DLL lo aguanta.
std::mutex helixMutex;

// En qué dispositivo arrancó, y cuántos lo usan. Con helixMutex. Arranca una vez y así se queda: cerrarlo también cerraría el NGX
// que arranca por su cuenta, el mismo del DLSS del juego (supuesto). No se libera al salir: para entonces D3D12 puede ya no estar.
struct Session {
    ComPtr<ID3D12Device> device;
    int users = 0;
};
Session& session() {
    static Session& s = *new Session;
    return s;
}

void stop(const HelixLibrary& helix) {
    helix.shutdown(session().device.Get());
    session().device = nullptr;
}

void startOn(const HelixLibrary& helix, ID3D12Device* device) {
    Session& s = session();
    if (s.device.Get() == device) return;
    if (s.users) throw HrError(HRESULT_FROM_WIN32(ERROR_BUSY), "HelixSR is still generating on another GPU");
    if (s.device) stop(helix);
    static const std::byte noInfo[256]{};  // NVSDK_NGX_FeatureCommonInfo: sin rutas ni registro
    must(helix.init(0x1337, L".", device, 0x15, noInfo), "starting it");
    s.device = device;
}

// Cuántas veces hubo que crear otro porque el juego cambió sus datos. Demasiadas seguidas es resolución dinámica: casi no
// generaría. Del hilo que genera.
class Restarts {
public:
    // false: ya fueron demasiadas.
    bool another() {
        const double now = nowMs();
        double& oldest = at_[next_];
        if (oldest && now - oldest < kWindowMs) return false;
        oldest = now;
        next_ = (next_ + 1) % kMost;
        return true;
    }
    void clear() { *this = {}; }

private:
    static constexpr std::size_t kMost = 8;
    static constexpr double kWindowMs = 30'000;
    double at_[kMost]{};
    std::size_t next_ = 0;
};
thread_local Restarts restarts;

std::atomic<unsigned> most = kMaxGenerated;

// La cámara como la dan los juegos a DLSS: matrices de mano izquierda, por filas. Con la profundidad invertida, cerca y lejos se
// intercambian.
struct Camera {
    float near_ = 0, far_ = 0, fov = 1;
    float toClip[16]{}, fromClip[16]{};
};
void setCamera(Camera& c, const FrameInputs& in, float aspect) {
    c.near_ = std::min(in.cameraNear, in.cameraFar);
    c.far_ = std::max(in.cameraNear, in.cameraFar);
    // Sin plano lejano, OptiScaler escribe cercano + 1 (Streamline_Inputs.cpp).
    const bool infinite = in.depthInfinite || !std::isfinite(c.far_) || c.far_ == c.near_ + 1.0f;
    if (!std::isfinite(c.near_) || !(c.near_ > 0)) c.near_ = 0.1f;
    if (infinite || !(c.far_ > c.near_)) c.far_ = c.near_ * 1e7f;
    c.fov = in.cameraFov > 0 ? in.cameraFov : 1;
    const float atZero = in.depthInverted ? c.far_ : c.near_, atOne = in.depthInverted ? c.near_ : c.far_;
    const float y = 1 / std::tan(c.fov / 2), q = atOne / (atOne - atZero);
    c.toClip[0] = y / aspect;
    c.toClip[5] = y;
    c.toClip[10] = q;
    c.toClip[11] = 1;
    c.toClip[14] = -q * atZero;
    c.fromClip[0] = aspect / y;
    c.fromClip[5] = 1 / y;
    c.fromClip[11] = -1 / (q * atZero);
    c.fromClip[14] = 1;
    c.fromClip[15] = 1 / atZero;
}

class HelixInterpolator final : public Interpolator {
public:
    explicit HelixInterpolator(ID3D12Device* device) : helix_(loadHelix()) {
        std::lock_guard lock(helixMutex);
        startOn(helix_, device);
        must(helix_.populate(&parameters_), "asking what it can do");
        const int count = parameters_.GetOr<int>("DLSSG.MultiFrameCountMax", 0);
        if (count < 1) throw HrError(DXGI_ERROR_UNSUPPORTED, "HelixSR says it can't generate frames on this GPU");
        most = most_ = std::min(static_cast<unsigned>(count), kMaxGenerated);
        logLine("HelixSR: up to %ux%s", most_ + 1, most_ < kMaxGenerated ? ", set by MaxGeneratedFrames in helixsr.ini" : "");
        ++session().users;
    }
    // Quien lo destruye ya esperó a la GPU.
    ~HelixInterpolator() override {
        std::lock_guard lock(helixMutex);
        if (feature_) helix_.release(feature_);
        Session& s = session();
        // Si la GPU se reinició, Windows no da otro dispositivo mientras alguien guarde este.
        if (!--s.users && FAILED(s.device->GetDeviceRemovedReason())) stop(helix_);
    }

    void record(ID3D12GraphicsCommandList* list, const FrameImages& i, const FrameInputs& in, bool follows, unsigned index, Generation what) override {
        if (tooManyRestarts_) {
            restarts.clear();
            throw HrError(E_ABORT, "this game keeps changing its render resolution, and HelixSR has to start over each time. Turn dynamic resolution off to use it");
        }
        std::lock_guard lock(helixMutex);
        const auto desc = i.real->GetDesc();
        const ImageSize screen{static_cast<std::uint32_t>(desc.Width), desc.Height};
        if (!feature_) create(list, screen, desc.Format, in);
        if (index == 0) {
            ++frame_;
            error_ = NGX_SUCCESS;
        }
        ID3D12Resource* const output = i.generated[index].Get();
        // En el frame que falte llega una copia del real, que no serviría.
        ID3D12Resource* const hudless = in.separateUi && in.hudless ? i.hudless.Get() : nullptr;
        if (in.separateUi && index == 0) hudlessArrived(hudless != nullptr);

        // Todas las lee en sus shaders, también la profundidad y los vectores: lo dijo la capa de depuración.
        constexpr auto kRest = D3D12_RESOURCE_STATE_COMMON;
        constexpr auto kRead = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
        constexpr auto kOutput = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
        const UINT images = hudless ? 5 : 4;
        const D3D12_RESOURCE_BARRIER before[] = {transition(i.real.Get(), kRest, kRead), transition(i.depth.Get(), kRest, kRead),
                                                 transition(i.motion.Get(), kRest, kRead), transition(output, kRest, kOutput), transition(hudless, kRest, kRead)};
        list->ResourceBarrier(images, before);
        setImages(i, in, screen, hudless, output);
        setCameraOf(in, screen);
        parameters_.Set("DLSSG.Reset", follows ? 0u : 1u);
        parameters_.Set("DLSSG.BackbufferFrameID", frame_);
        parameters_.Set("DLSSG.MultiFrameCount", what.count);
        parameters_.Set("DLSSG.MultiFrameIndex", index + 1);
        const NGXResult result = helix_.evaluate(list, feature_, &parameters_, nullptr);
        const D3D12_RESOURCE_BARRIER after[] = {transition(i.real.Get(), kRead, kRest), transition(i.depth.Get(), kRead, kRest),
                                                transition(i.motion.Get(), kRead, kRest), transition(output, kOutput, kRest), transition(hudless, kRead, kRest)};
        list->ResourceBarrier(images, after);
        if (error_ == NGX_SUCCESS) error_ = result;
        if (index + 1 == what.count) countFailures();
    }
    unsigned maxGenerated() const override { return most_; }
    bool canGoAhead() const override { return false; }
    bool succeeded() const override { return feature_ && error_ == NGX_SUCCESS; }
    // Si cambia el tamaño de los datos se rehace él solo, pero deteniendo ~54 ms al hilo que presenta. Mejor crear otro en el
    // hilo aparte: solo se detiene ~12 ms al soltar este, y mientras tanto salen los reales.
    bool fits(const FrameInputs& in) const override {
        const bool unchanged = !feature_ || (same(in.depth, made_.depth) && same(in.motion, made_.motion) && in.depthInverted == made_.depthInverted &&
                                         in.motionJittered == made_.motionJittered && in.color == made_.color);
        if (unchanged || tooManyRestarts_) return true;
        tooManyRestarts_ = !restarts.another();
        return tooManyRestarts_;  // record() dice por qué
    }

private:
    static constexpr unsigned kGiveUp = 30;  // frames seguidos sin generar

    static bool same(ImageSize a, ImageSize b) { return a.width == b.width && a.height == b.height; }

    // Uno suelto puede salir bien en el siguiente; si ya no sale ninguno, que se siga con XeFG.
    void countFailures() {
        if (error_ == NGX_SUCCESS) {
            failures_ = 0;
            return;
        }
        if (++failures_ == 1) logLine("HelixSR: a frame wasn't generated (NGX error %08X)", error_);
        if (failures_ >= kGiveUp) must(error_, "generating frames");
    }

    void create(ID3D12GraphicsCommandList* list, ImageSize screen, DXGI_FORMAT format, const FrameInputs& in) {
        made_ = in;
        parameters_.Set("Width", screen.width);
        parameters_.Set("Height", screen.height);
        parameters_.Set("DLSSG.BackbufferFormat", static_cast<unsigned>(format));
        parameters_.Set("CreationNodeMask", 1u);
        parameters_.Set("VisibilityNodeMask", 1u);
        must(helix_.create(list, NGX_FEATURE_FRAME_GENERATION, &parameters_, &feature_), "creating it");
        // Lo que no cambia de un frame a otro.
        parameters_.Set("DLSSG.UI", static_cast<ID3D12Resource*>(nullptr));
        parameters_.Set("DLSSG.OutputReal", static_cast<ID3D12Resource*>(nullptr));
        parameters_.Set("DLSSG.EnableInterp", 1u);
        parameters_.Set("DLSSG.IsRecording", 1u);
        parameters_.Set("DLSSG.CameraMotionIncluded", 1u);
        parameters_.Set("DLSSG.OrthoProjection", 0u);
        parameters_.Set("DLSSG.MvecDilated", 0u);
        parameters_.Set("DLSSG.NotRenderingGameFrames", 0u);
        parameters_.Set("DLSSG.CameraPinholeOffsetX", 0.0f);
        parameters_.Set("DLSSG.CameraPinholeOffsetY", 0.0f);
        // OptiScaler no nos da cómo se movió la cámara. Los vectores ya lo incluyen.
        for (const char* name : {"DLSSG.ClipToLensClip", "DLSSG.ClipToPrevClip", "DLSSG.PrevClipToClip"}) parameters_.Set(name, static_cast<void*>(identity_));
        parameters_.Set("DLSSG.CameraViewToClip", static_cast<void*>(camera_.toClip));
        parameters_.Set("DLSSG.ClipToCameraView", static_cast<void*>(camera_.fromClip));
    }

    void setImages(const FrameImages& i, const FrameInputs& in, ImageSize screen, ID3D12Resource* hudless, ID3D12Resource* output) {
        NgxParameters& p = parameters_;
        p.Set("DLSSG.Backbuffer", i.real.Get());
        p.Set("DLSSG.HUDLess", hudless);
        p.Set("DLSSG.Depth", i.depth.Get());
        p.Set("DLSSG.MVecs", i.motion.Get());
        p.Set("DLSSG.OutputInterpolated", output);
        // Los datos ocupan la esquina de sus texturas.
        size("DLSSG.BackbufferSubrectWidth", "DLSSG.BackbufferSubrectHeight", screen);
        size("DLSSG.HUDLessSubrectWidth", "DLSSG.HUDLessSubrectHeight", screen);
        size("DLSSG.OutputInterpolatedSubrectWidth", "DLSSG.OutputInterpolatedSubrectHeight", screen);
        size("DLSSG.DepthSubrectWidth", "DLSSG.DepthSubrectHeight", in.depth);
        size("DLSSG.MVecsSubrectWidth", "DLSSG.MVecsSubrectHeight", in.motion);
        p.Set("DLSSG.MvecScaleX", in.motionScaleX);
        p.Set("DLSSG.MvecScaleY", in.motionScaleY);
        p.Set("DLSSG.MvecJittered", in.motionJittered ? 1u : 0u);
        p.Set("DLSSG.JitterOffsetX", in.jitterX);
        p.Set("DLSSG.JitterOffsetY", in.jitterY);
        p.Set("DLSSG.DepthInverted", in.depthInverted ? 1u : 0u);
        p.Set("DLSSG.ColorBuffersHDR", in.color != ColorEncoding::Srgb ? 1u : 0u);
    }

    void setCameraOf(const FrameInputs& in, ImageSize screen) {
        const float aspect = static_cast<float>(screen.width) / static_cast<float>(screen.height);
        setCamera(camera_, in, aspect);
        parameters_.Set("DLSSG.CameraNear", camera_.near_);
        parameters_.Set("DLSSG.CameraFar", camera_.far_);
        parameters_.Set("DLSSG.CameraFOV", camera_.fov);
        parameters_.Set("DLSSG.CameraAspectRatio", aspect);
        const bool known = in.forward.x != 0 || in.forward.y != 0 || in.forward.z != 0;  // si no, una quieta cualquiera
        vector("DLSSG.CameraPosX", "DLSSG.CameraPosY", "DLSSG.CameraPosZ", in.position);
        vector("DLSSG.CameraUpX", "DLSSG.CameraUpY", "DLSSG.CameraUpZ", known ? in.up : Vector3{0, 0, 1});
        vector("DLSSG.CameraRightX", "DLSSG.CameraRightY", "DLSSG.CameraRightZ", known ? in.right : Vector3{0, 1, 0});
        vector("DLSSG.CameraFwdX", "DLSSG.CameraFwdY", "DLSSG.CameraFwdZ", known ? in.forward : Vector3{1, 0, 0});
    }

    void size(const char* width, const char* height, ImageSize s) {
        parameters_.Set(width, s.width);
        parameters_.Set(height, s.height);
    }
    void vector(const char* x, const char* y, const char* z, const Vector3& v) {
        parameters_.Set(x, v.x);
        parameters_.Set(y, v.y);
        parameters_.Set(z, v.z);
    }

    const HelixLibrary& helix_;
    NgxParameters parameters_;
    NGXHandle* feature_ = nullptr;
    Camera camera_;
    FrameInputs made_;  // los datos con que se creó
    mutable bool tooManyRestarts_ = false;
    NGXResult error_ = NGX_SUCCESS;  // el primero de este frame
    float identity_[16]{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    unsigned most_ = 0, frame_ = 0, failures_ = 0;
};

}  // namespace

unsigned helixMaxGenerated() { return most; }

std::unique_ptr<Interpolator> createHelix(ID3D12Device* device) { return std::make_unique<HelixInterpolator>(device); }
