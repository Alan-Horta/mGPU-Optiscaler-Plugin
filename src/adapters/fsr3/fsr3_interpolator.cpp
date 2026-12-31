#include "adapters/fsr3/fsr3_interpolator.h"

#include "adapters/fsr3/fsr3_library.h"
#include "adapters/xefg/hudless.h"
#include "common/log.h"

#include <dx12/ffx_api_dx12.h>
#include <ffx_framegeneration.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <mutex>
#include <optional>
#include <vector>

namespace {

std::mutex versionMutex;
std::string version;

void must(ffxReturnCode_t code, const char* what) {
    if (code != FFX_API_RETURN_OK) throw HrError(E_FAIL, std::format("FSR 3: {} failed (ffx error {})", what, code));
}

struct Camera {
    float near_, far_, fov;
};
// FSR 3 divide entre estos números y el juego puede no darlos.
Camera cameraOf(const FrameInputs& in) {
    Camera c{std::min(in.cameraNear, in.cameraFar), std::max(in.cameraNear, in.cameraFar), in.cameraFov};
    // Si el lejano es infinito, OptiScaler escribe cercano + 1 (Streamline_Inputs.cpp) y lo avisa con una opción que el
    // juego puede cambiar en marcha sin que lleguemos a saberlo. Tomado como real, todo quedaría pegado a la cámara.
    const bool infinite = in.depthInfinite || !std::isfinite(c.far_) || c.far_ == c.near_ + 1.0f;
    if (!std::isfinite(c.near_) || !(c.near_ > 0)) c.near_ = 0.1f;
    // Para una cámara sin plano lejano AMD tiene una opción al crearse, con la misma cuenta que uno muy lejano
    // (setupDeviceDepthToViewSpaceDepthParams). Así no hay que crearlo otra vez cuando el juego la cambia.
    if (infinite || !(c.far_ > c.near_)) c.far_ = c.near_ * 1e7f;
    if (!(c.fov > 0)) c.fov = 1;
    return c;
}

uint32_t transferOf(ColorEncoding c) {
    switch (c) {
        case ColorEncoding::Pq: return FFX_API_BACKBUFFER_TRANSFER_FUNCTION_PQ;
        case ColorEncoding::ScRgb: return FFX_API_BACKBUFFER_TRANSFER_FUNCTION_SCRGB;
        default: return FFX_API_BACKBUFFER_TRANSFER_FUNCTION_SRGB;
    }
}

void put(float (&to)[3], const Vector3& v) {
    to[0] = v.x;
    to[1] = v.y;
    to[2] = v.z;
}

FfxApiResource readable(ID3D12Resource* r) { return ffxApiGetResourceDX12(r, FFX_API_RESOURCE_STATE_COMPUTE_READ); }

class Fsr3Interpolator final : public Interpolator {
public:
    explicit Fsr3Interpolator(ID3D12Device* device) : ffx_(loadFsr3()), device_(device) {}
    // Quien lo destruye ya esperó a la GPU.
    ~Fsr3Interpolator() override {
        if (context_) ffx_.destroy(&context_, nullptr);
    }

    void record(ID3D12GraphicsCommandList* list, const FrameImages& i, const FrameInputs& in, bool follows, unsigned, Generation) override {
        succeeded_ = false;
        const auto desc = i.real->GetDesc();
        const ImageSize screen{static_cast<std::uint32_t>(desc.Width), desc.Height};
        const auto flags = flagsFor(in, screen);
        if (!flags) {
            // Uno suelto puede ser un cambio de resolución a medias: ese frame se queda sin generar.
            frame_ += 2;  // con un salto olvida el anterior
            if (++unusable_ < kGiveUp) return;
            throw HrError(E_INVALIDARG, std::format("FSR 3 can't use this game's motion vectors: {}x{}, with a depth of {}x{}", in.motion.width, in.motion.height,
                                                    in.depth.width, in.depth.height));
        }
        unusable_ = 0;
        if (!context_) create(*flags, desc.Format, screen);
        ++frame_;  // de uno en uno: con cualquier salto, FSR 3 olvida el anterior

        ID3D12Resource* const output = i.generated[0].Get();
        // Sin ella separa peor la interfaz, pero genera. En el frame que falte llega una copia del real, que no serviría.
        ID3D12Resource* const hudless = in.separateUi && in.hudless ? i.hudless.Get() : nullptr;
        if (in.separateUi) hudlessArrived(hudless != nullptr);
        constexpr auto kRest = D3D12_RESOURCE_STATE_COMMON;
        constexpr auto kRead = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
        constexpr auto kWrite = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
        const UINT images = hudless ? 5 : 4;
        const D3D12_RESOURCE_BARRIER before[] = {transition(i.real.Get(), kRest, kRead), transition(i.depth.Get(), kRest, kRead),
                                                 transition(i.motion.Get(), kRest, kRead), transition(output, kRest, kWrite), transition(hudless, kRest, kRead)};
        list->ResourceBarrier(images, before);
        const FfxApiRect2D whole{0, 0, static_cast<int32_t>(screen.width), static_cast<int32_t>(screen.height)};
        configure(hudless, whole);
        prepare(list, i, in);
        generate(list, i.real.Get(), output, in, whole, follows);
        const D3D12_RESOURCE_BARRIER after[] = {transition(i.real.Get(), kRead, kRest), transition(i.depth.Get(), kRead, kRest),
                                                transition(i.motion.Get(), kRead, kRest), transition(output, kWrite, kRest), transition(hudless, kRead, kRest)};
        list->ResourceBarrier(images, after);
        succeeded_ = true;
    }
    unsigned maxGenerated() const override { return kFsr3MaxGenerated; }
    bool canGoAhead() const override { return false; }
    bool succeeded() const override { return succeeded_; }
    bool fits(const FrameInputs& in) const override {
        const auto flags = context_ ? flagsFor(in, screen_) : std::nullopt;
        if (!flags) return true;  // con los que no sirven, record() dice por qué
        // Si todo mide como la pantalla, da igual de cuál de los dos tamaños los lea.
        const uint32_t either = same(in.motion, screen_) && same(in.depth, screen_) ? FFX_FRAMEGENERATION_ENABLE_DISPLAY_RESOLUTION_MOTION_VECTORS : 0;
        return (*flags | either) == (flags_ | either);
    }

private:
    static constexpr unsigned kGiveUp = 30;  // frames seguidos que no puede leer

    static bool same(ImageSize a, ImageSize b) { return a.width == b.width && a.height == b.height; }
    // Lo que se decide al crearlo. Vacío si esos datos no se pueden usar.
    static std::optional<uint32_t> flagsFor(const FrameInputs& in, ImageSize screen) {
        uint32_t flags = FFX_FRAMEGENERATION_ENABLE_HIGH_DYNAMIC_RANGE * (in.color != ColorEncoding::Srgb);
        if (in.depthInverted) flags |= FFX_FRAMEGENERATION_ENABLE_DEPTH_INVERTED;
        if (in.motionJittered) flags |= FFX_FRAMEGENERATION_ENABLE_MOTION_VECTORS_JITTER_CANCELLATION;
        // Los lee al tamaño de la profundidad o al de la pantalla, no a otro.
        if (!same(in.motion, in.depth)) {
            if (!same(in.motion, screen)) return std::nullopt;
            flags |= FFX_FRAMEGENERATION_ENABLE_DISPLAY_RESOLUTION_MOTION_VECTORS;
        }
        return flags;
    }

    // En una RX 9000 la misma DLL usa de entrada la versión con red neuronal, que es otra cosa y pesa más.
    std::optional<uint64_t> versionThree() const {
        ffxQueryDescGetVersions q{};
        q.header.type = FFX_API_QUERY_DESC_TYPE_GET_VERSIONS;
        q.createDescType = FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION;
        q.device = device_.Get();
        uint64_t count = 0;
        q.outputCount = &count;
        if (ffx_.query(nullptr, &q.header) != FFX_API_RETURN_OK || !count) return std::nullopt;
        std::vector<uint64_t> ids(count);
        std::vector<const char*> names(count);
        q.versionIds = ids.data();
        q.versionNames = names.data();
        if (ffx_.query(nullptr, &q.header) != FFX_API_RETURN_OK) return std::nullopt;
        for (std::size_t i = 0; i < std::min<std::size_t>(count, ids.size()); ++i) {
            if (names[i] && names[i][0] == '3') return ids[i];
        }
        return std::nullopt;
    }

    void create(uint32_t flags, DXGI_FORMAT format, ImageSize screen) {
        ffxCreateBackendDX12Desc backend{};
        backend.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_DX12;
        backend.device = device_.Get();
        ffxOverrideVersion three{};
        three.header.type = FFX_API_DESC_TYPE_OVERRIDE_VERSION;
        if (const auto id = versionThree()) {
            three.versionId = *id;
            backend.header.pNext = &three.header;
        }
        ffxCreateContextDescFrameGeneration d{};
        d.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION;
        d.header.pNext = &backend.header;
        d.flags = flags;
        // El máximo es la pantalla: la resolución de los datos puede cambiar sin crearlo otra vez.
        d.displaySize = d.maxRenderSize = {screen.width, screen.height};
        d.backBufferFormat = ffxApiGetSurfaceFormatDX12(format);
        must(ffx_.create(&context_, &d.header, nullptr), "creating it");
        flags_ = flags;
        screen_ = screen;
        ffxQueryGetProviderVersion v{};
        v.header.type = FFX_API_QUERY_DESC_TYPE_GET_PROVIDER_VERSION;
        const bool known = ffx_.query(&context_, &v.header) == FFX_API_RETURN_OK && v.versionName;
        std::lock_guard lock(versionMutex);
        version = known ? v.versionName : "?";
        logLine("FSR 3: version %s, flags 0x%X", version.c_str(), flags);
    }

    void configure(ID3D12Resource* hudless, const FfxApiRect2D& whole) {
        ffxConfigureDescFrameGeneration d{};
        d.header.type = FFX_API_CONFIGURE_DESC_TYPE_FRAMEGENERATION;
        d.frameGenerationEnabled = true;
        d.flags = FFX_FRAMEGENERATION_FLAG_NO_SWAPCHAIN_CONTEXT_NOTIFY;
        if (hudless) d.HUDLessColor = readable(hudless);
        d.generationRect = whole;
        d.frameID = frame_;
        must(ffx_.configure(&context_, &d.header), "configuring it");
    }

    void prepare(ID3D12GraphicsCommandList* list, const FrameImages& i, const FrameInputs& in) {
        ffxDispatchDescFrameGenerationPrepareCameraInfo where{};
        where.header.type = FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE_CAMERAINFO;
        put(where.cameraPosition, in.position);
        put(where.cameraUp, in.up);
        put(where.cameraRight, in.right);
        put(where.cameraForward, in.forward);
        ffxDispatchDescFrameGenerationPrepare d{};
        d.header.type = FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE;
        d.header.pNext = &where.header;
        d.frameID = frame_;
        d.commandList = list;
        d.renderSize = {in.depth.width, in.depth.height};
        d.jitterOffset = {in.jitterX, in.jitterY};
        d.motionVectorScale = {in.motionScaleX, in.motionScaleY};
        d.frameTimeDelta = 1000.0f / 60;  // la pide, pero sus shaders no la usan
        const Camera camera = cameraOf(in);
        d.cameraNear = camera.near_;
        d.cameraFar = camera.far_;
        d.cameraFovAngleVertical = camera.fov;
        d.viewSpaceToMetersFactor = 1;
        d.depth = readable(i.depth.Get());
        d.motionVectors = readable(i.motion.Get());
        must(ffx_.dispatch(&context_, &d.header), "preparing a frame");
    }

    void generate(ID3D12GraphicsCommandList* list, ID3D12Resource* real, ID3D12Resource* output, const FrameInputs& in, const FfxApiRect2D& whole, bool follows) {
        ffxDispatchDescFrameGeneration d{};
        d.header.type = FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION;
        d.commandList = list;
        d.presentColor = readable(real);
        d.outputs[0] = ffxApiGetResourceDX12(output, FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);
        d.numGeneratedFrames = 1;
        d.reset = !follows;
        d.backbufferTransferFunction = transferOf(in.color);
        // Solo cuenta en HDR, para comparar brillos. El juego no dice el suyo: 1000 nits es lo común.
        d.minMaxLuminance[0] = 0;
        d.minMaxLuminance[1] = 1000;
        d.generationRect = whole;
        d.frameID = frame_;
        must(ffx_.dispatch(&context_, &d.header), "generating a frame");
    }

    const Fsr3Library& ffx_;
    const ComPtr<ID3D12Device> device_;
    ffxContext context_ = nullptr;
    uint32_t flags_ = 0;
    ImageSize screen_;
    uint64_t frame_ = 0;
    unsigned unusable_ = 0;  // seguidos
    bool succeeded_ = false;
};

}  // namespace

std::unique_ptr<Interpolator> createFsr3(ID3D12Device* device) { return std::make_unique<Fsr3Interpolator>(device); }

std::string fsr3Version() {
    std::lock_guard lock(versionMutex);
    return version;
}
