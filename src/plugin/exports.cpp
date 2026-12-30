// Facade: lo que OptiScaler carga, las cinco funciones de la interfaz de FidelityFX (headers MIT de AMD).
// Las pestañas del menú entran por menu.cpp.
#include "adapters/xefg/hudless.h"
#include "common/log.h"
#include "plugin/assembly.h"
#include "plugin/generation_inputs.h"
#include "plugin/version.h"

#include <memory>
#include <mutex>

namespace {

struct Context {
    std::shared_ptr<GameOutput> output;  // vacía en el contexto de generación
    // Solo en el de generación:
    UINT32 generationFlags = 0;
    FfxApiResource hudless{};  // la imagen sin interfaz de hudlessFrame; vale hasta su Present
    UINT64 hudlessFrame = 0;
};

// La salida en uso. Prepare llega por el contexto de generación, que no dice a cuál pertenece.
std::mutex activeMutex;
std::shared_ptr<GameOutput> active;

void setActive(const std::shared_ptr<GameOutput>& output) {
    std::lock_guard lock(activeMutex);
    active = output;
}
void clearActive(const std::shared_ptr<GameOutput>& output) {
    std::lock_guard lock(activeMutex);
    if (active == output) active.reset();
}
std::shared_ptr<GameOutput> getActive() {
    std::lock_guard lock(activeMutex);
    return active;
}

ffxReturnCode_t createSwapChain(ffxContext* out, const std::optional<SwapChainRequest>& request) {
    if (!request) return FFX_API_RETURN_ERROR_PARAMETER;
    try {
        // El hilo que presenta vive en este DLL: que no lo descarguen.
        HMODULE self = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCWSTR>(&createSwapChain), &self);
        auto context = std::make_unique<Context>();
        ComPtr<GameSwapChain> swapchain = assembleSwapChain(*request);
        context->output = swapchain->output();
        *request->out = swapchain.Detach();
        setActive(context->output);
        *out = context.release();
        return FFX_API_RETURN_OK;
    } catch (const std::exception& e) {
        logLine("NO SE PUDO CREAR LA SALIDA: %s", e.what());
        return FFX_API_RETURN_ERROR_RUNTIME_ERROR;
    }
}

}  // namespace

extern "C" {

__declspec(dllexport) ffxReturnCode_t ffxCreateContext(ffxContext* context, ffxCreateContextDescHeader* desc, const ffxAllocationCallbacks*) {
    if (!context || !desc) return FFX_API_RETURN_ERROR_PARAMETER;
    if (desc->type == FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATIONSWAPCHAIN_FOR_HWND_DX12) {
        return createSwapChain(context, SwapChainRequest::from(*reinterpret_cast<const ffxCreateContextDescFrameGenerationSwapChainForHwndDX12*>(desc)));
    }
    if (desc->type == FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATIONSWAPCHAIN_NEW_DX12) {
        return createSwapChain(context, SwapChainRequest::from(*reinterpret_cast<const ffxCreateContextDescFrameGenerationSwapChainNewDX12*>(desc)));
    }
    if (desc->type == FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION) {
        const auto* d = reinterpret_cast<const ffxCreateContextDescFrameGeneration*>(desc);
        logLine("contexto de generación: render máximo %ux%u, pantalla %ux%u, opciones 0x%X", d->maxRenderSize.width, d->maxRenderSize.height,
                d->displaySize.width, d->displaySize.height, d->flags);
        auto generation = std::make_unique<Context>();
        generation->generationFlags = d->flags;
        *context = generation.release();
        return FFX_API_RETURN_OK;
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
        logLine("el juego da la imagen sin interfaz: %ux%u, formato %u", i.width, i.height, i.format);
    }
    return FFX_API_RETURN_OK;
}

__declspec(dllexport) ffxReturnCode_t ffxDispatch(ffxContext* context, const ffxDispatchDescHeader* desc) {
    if (desc && desc->type == FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE) {
        const auto& prepare = *reinterpret_cast<const ffxDispatchDescFrameGenerationPrepare*>(desc);
        logInputs(prepare);
        if (const auto output = getActive()) {
            const Context* const generation = context ? static_cast<const Context*>(*context) : nullptr;
            const bool hasHudless = generation && generation->hudlessFrame == prepare.frameID;
            output->captureInputs(inputTextures(prepare, generation ? generation->generationFlags : 0,
                                                   hasHudless ? generation->hudless : FfxApiResource{}, wantsHudless()));
        }
    }
    return FFX_API_RETURN_OK;
}

__declspec(dllexport) ffxReturnCode_t ffxQuery(ffxContext*, ffxQueryDescHeader* desc) {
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
