// Facade: lo que OptiScaler carga, las cinco funciones de la interfaz de FidelityFX (headers MIT de AMD).
// Las pestañas del menú entran por menu.cpp.
#include "adapters/xefg/hudless.h"
#include "common/log.h"
#include "plugin/assembly.h"
#include "plugin/generation_inputs.h"
#include "plugin/version.h"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>

namespace {

struct Context {
    std::shared_ptr<GameOutput> output;  // vacía en el contexto de generación
    // En Vulkan, la swapchain es del contexto; en DXGI, del juego.
    std::unique_ptr<VulkanSwapchain> vulkan;
    // Solo en el de generación:
    UINT32 generationFlags = 0;
    FfxApiResource hudless{};  // la imagen sin interfaz de hudlessFrame; vale hasta su Present
    UINT64 hudlessFrame = 0;
};

// La salida en uso. Prepare llega por el contexto de generación, que no dice a cuál pertenece.
struct Active {
    std::shared_ptr<GameOutput> output;
    GameApi api = GameApi::D3D12;
};
std::mutex activeMutex;
Active active;
std::atomic<HWND> vulkanWindow = nullptr;  // ver OptiFgSetWindow
std::atomic<void (*)()> vulkanPresented = nullptr;  // ver OptiFgSetPresentCallback

void setActive(const Context& c) {
    std::lock_guard lock(activeMutex);
    active = {c.output, c.vulkan ? GameApi::Vulkan : GameApi::D3D12};
}
void clearActive(const std::shared_ptr<GameOutput>& output) {
    std::lock_guard lock(activeMutex);
    if (active.output == output) active = {};
}
Active getActive() {
    std::lock_guard lock(activeMutex);
    return active;
}

// OptiScaler sigue con la pantalla normal del juego; el menú dice por qué.
void outputFailed(const std::exception& e) {
    logLine("COULDN'T CREATE THE OUTPUT: %s", e.what());
    statusBoard().failed(e.what());
}

// create llena output y le da la swapchain al juego.
ffxReturnCode_t createSwapChain(ffxContext* out, const std::function<void(Context&)>& create) {
    try {
        // El hilo que presenta vive en este DLL: que no lo descarguen.
        HMODULE self = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCWSTR>(&createSwapChain), &self);
        auto context = std::make_unique<Context>();
        create(*context);
        setActive(*context);
        *out = context.release();
        return FFX_API_RETURN_OK;
    } catch (const std::exception& e) {
        outputFailed(e);
        return FFX_API_RETURN_ERROR_RUNTIME_ERROR;
    }
}

ffxReturnCode_t createForDxgi(ffxContext* out, const std::optional<SwapChainRequest>& request) {
    if (!request) return FFX_API_RETURN_ERROR_PARAMETER;
    return createSwapChain(out, [&](Context& c) {
        ComPtr<GameSwapChain> swapchain = assembleSwapChain(*request);
        c.output = swapchain->output();
        *request->out = swapchain.Detach();
    });
}

ffxReturnCode_t createForVulkan(ffxContext* out, const VulkanRequest& request) {
    return createSwapChain(out, [&](Context& c) {
        c.vulkan = assembleVulkanSwapchain(request);
        c.output = c.vulkan->output();
        *request.out = c.vulkan->handle();
    });
}

}  // namespace

extern "C" {

// Opcional, en plugin_sdk/optiscaler_plugin.h de OptiScaler (parche 0009): la ventana de la swapchain de Vulkan que va a
// crear. FFX no la pide, y a una VkSurfaceKHR no se le puede preguntar.
__declspec(dllexport) void OptiFgSetWindow(void* window) { vulkanWindow = static_cast<HWND>(window); }

// Opcional, parche 0011: a quién avisar de cada imagen que sale. OptiScaler cuenta los fps de Vulkan en
// vkQueuePresentKHR, y por ahí no pasan las nuestras.
__declspec(dllexport) void OptiFgSetPresentCallback(void (*presented)()) { vulkanPresented = presented; }

__declspec(dllexport) ffxReturnCode_t ffxCreateContext(ffxContext* context, ffxCreateContextDescHeader* desc, const ffxAllocationCallbacks*) {
    if (!context || !desc) return FFX_API_RETURN_ERROR_PARAMETER;
    if (desc->type == FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATIONSWAPCHAIN_FOR_HWND_DX12) {
        return createForDxgi(context, SwapChainRequest::from(*reinterpret_cast<const ffxCreateContextDescFrameGenerationSwapChainForHwndDX12*>(desc)));
    }
    if (desc->type == FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATIONSWAPCHAIN_NEW_DX12) {
        return createForDxgi(context, SwapChainRequest::from(*reinterpret_cast<const ffxCreateContextDescFrameGenerationSwapChainNewDX12*>(desc)));
    }
    if (desc->type == FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION) {
        const auto* d = reinterpret_cast<const ffxCreateContextDescFrameGeneration*>(desc);
        logLine("generation context: max render %ux%u, screen %ux%u, flags 0x%X", d->maxRenderSize.width, d->maxRenderSize.height,
                d->displaySize.width, d->displaySize.height, d->flags);
        auto generation = std::make_unique<Context>();
        generation->generationFlags = d->flags;
        *context = generation.release();
        return FFX_API_RETURN_OK;
    }
    try {
        if (auto request = VulkanRequest::from(*desc, vulkanWindow)) {
            request->onPresented = vulkanPresented;
            return createForVulkan(context, *request);
        }
    } catch (const std::exception& e) {
        outputFailed(e);
        return FFX_API_RETURN_ERROR_PARAMETER;
    }
    return FFX_API_RETURN_ERROR_UNKNOWN_DESCTYPE;
}

__declspec(dllexport) ffxReturnCode_t ffxDestroyContext(ffxContext* context, const ffxAllocationCallbacks*) {
    if (!context) return FFX_API_RETURN_ERROR_PARAMETER;
    const std::unique_ptr<Context> owned(static_cast<Context*>(*context));
    *context = nullptr;
    if (owned && owned->output) {
        clearActive(owned->output);
        owned->output->shutdown();
    }
    return FFX_API_RETURN_OK;
}

// Lo único que se usa es la imagen sin interfaz. OptiScaler la da justo antes del Prepare de su frame, en el mismo hilo.
__declspec(dllexport) ffxReturnCode_t ffxConfigure(ffxContext* context, const ffxConfigureDescHeader* desc) {
    if (!context || !*context || !desc || desc->type != FFX_API_CONFIGURE_DESC_TYPE_FRAMEGENERATION) return FFX_API_RETURN_OK;
    const auto& d = *reinterpret_cast<const ffxConfigureDescFrameGeneration*>(desc);
    Context& generation = *static_cast<Context*>(*context);
    generation.hudless = d.HUDLessColor;
    generation.hudlessFrame = d.frameID;
    if (d.HUDLessColor.resource && !isHudlessOffered()) {
        hudlessOffered();
        const auto& i = d.HUDLessColor.description;
        logLine("the game gives the image without UI: %ux%u, format %u", i.width, i.height, i.format);
    }
    return FFX_API_RETURN_OK;
}

__declspec(dllexport) ffxReturnCode_t ffxDispatch(ffxContext* context, const ffxDispatchDescHeader* desc) {
    if (desc && desc->type == FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE) {
        const auto& prepare = *reinterpret_cast<const ffxDispatchDescFrameGenerationPrepare*>(desc);
        logInputs(prepare);
        if (const auto [output, api] = getActive(); output) {
            const Context* const generation = context ? static_cast<const Context*>(*context) : nullptr;
            const bool hasHudless = generation && generation->hudlessFrame == prepare.frameID;
            output->captureInputs(inputTextures(api, prepare, generation ? generation->generationFlags : 0,
                                                   hasHudless ? generation->hudless : FfxApiResource{}, sendsHudless()));
        }
    }
    return FFX_API_RETURN_OK;
}

__declspec(dllexport) ffxReturnCode_t ffxQuery(ffxContext*, ffxQueryDescHeader* desc) {
    if (desc && answerVulkanQuery(*desc)) return FFX_API_RETURN_OK;
    if (!desc || desc->type != FFX_API_QUERY_DESC_TYPE_GET_VERSIONS) return FFX_API_RETURN_ERROR_UNKNOWN_DESCTYPE;
    auto* q = reinterpret_cast<ffxQueryDescGetVersions*>(desc);
    if (!q->outputCount) return FFX_API_RETURN_ERROR_PARAMETER;
    if (q->versionIds && q->versionNames && *q->outputCount) {
        q->versionIds[0] = 1;
        q->versionNames[0] = kVersion;
    }
    *q->outputCount = 1;
    return FFX_API_RETURN_OK;
}

}  // extern "C"
