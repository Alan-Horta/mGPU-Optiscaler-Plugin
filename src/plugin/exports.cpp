// Facade: lo que OptiScaler carga, las cinco funciones de la interfaz de FidelityFX (headers MIT de AMD).
// Las pestañas del menú entran por menu.cpp.
#include "common/log.h"
#include "plugin/assembly.h"
#include "plugin/generation_inputs.h"
#include "plugin/version.h"

#include <memory>
#include <mutex>

namespace {

struct Context {
    ComPtr<GameSwapChain> swapchain;  // vacío en el contexto de generación
    UINT32 generationFlags = 0;       // solo en el de generación
};

// La salida en uso. Prepare llega por el contexto de generación, que no dice a cuál pertenece.
// Su contexto la mantiene viva mientras esté aquí.
std::mutex activeMutex;
GameSwapChain* active = nullptr;

void setActive(GameSwapChain* swapchain) {
    std::lock_guard lock(activeMutex);
    active = swapchain;
}
void clearActive(GameSwapChain* swapchain) {
    std::lock_guard lock(activeMutex);
    if (active == swapchain) active = nullptr;
}
ComPtr<GameSwapChain> getActive() {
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
        context->swapchain = assembleSwapChain(*request);
        *request->out = ComPtr<GameSwapChain>(context->swapchain).Detach();
        setActive(context->swapchain.Get());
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
    if (owned && owned->swapchain) {
        clearActive(owned->swapchain.Get());
        owned->swapchain->shutdown();
    }
    return FFX_API_RETURN_OK;
}

__declspec(dllexport) ffxReturnCode_t ffxConfigure(ffxContext*, const ffxConfigureDescHeader*) { return FFX_API_RETURN_OK; }

__declspec(dllexport) ffxReturnCode_t ffxDispatch(ffxContext* context, const ffxDispatchDescHeader* desc) {
    if (desc && desc->type == FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE) {
        const auto& prepare = *reinterpret_cast<const ffxDispatchDescFrameGenerationPrepare*>(desc);
        logInputs(prepare);
        if (const auto swapchain = getActive()) {
            const UINT32 flags = context && *context ? static_cast<const Context*>(*context)->generationFlags : 0;
            swapchain->captureInputs(inputTextures(prepare, flags));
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
