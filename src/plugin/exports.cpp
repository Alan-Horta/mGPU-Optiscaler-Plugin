// Lo que OptiScaler carga: las cinco funciones de la interfaz de FidelityFX (headers MIT de AMD).
#include "../adapters/dxgi/game_swapchain.h"
#include "../adapters/support.h"

#include <ffx_api.h>
#include <ffx_framegeneration.h>
#include <dx12/ffx_api_dx12.h>

#include <memory>
#include <mutex>

namespace {

struct Context {
    ComPtr<GameSwapChain> swapchain;  // vacío en el contexto de generación
};

// Lo que el juego entrega para generar. En esta versión solo se registra cuando cambia.
struct Inputs {
    UINT32 width = 0, height = 0, flags = 0;
    UINT32 depthFormat = 0, depthWidth = 0, depthHeight = 0;
    UINT32 motionFormat = 0, motionWidth = 0, motionHeight = 0;
    float scaleX = 0, scaleY = 0;
    bool operator==(const Inputs&) const = default;
};

std::mutex inputsMutex;
Inputs lastInputs;
unsigned inputsLogged = 0;

ffxReturnCode_t createSwapChain(ffxContext* out, IDXGIFactory* factory, ID3D12CommandQueue* queue, HWND window,
                                const DXGI_SWAP_CHAIN_DESC1& desc, const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fullscreen,
                                IDXGISwapChain4** swapchain) {
    if (!factory || !queue || !window || !swapchain) return FFX_API_RETURN_ERROR_PARAMETER;
    try {
        // El hilo que presenta vive en este DLL: que no lo descarguen.
        HMODULE self = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCWSTR>(&createSwapChain), &self);
        auto context = std::make_unique<Context>();
        context->swapchain.Attach(new GameSwapChain(factory, queue, window, desc, fullscreen));
        *swapchain = ComPtr<GameSwapChain>(context->swapchain).Detach();
        *out = context.release();
        return FFX_API_RETURN_OK;
    } catch (const std::exception& e) {
        logLine("NO SE PUDO CREAR LA SALIDA: %s", e.what());
        return FFX_API_RETURN_ERROR_RUNTIME_ERROR;
    }
}

void logInputs(const ffxDispatchDescFrameGenerationPrepare& d) {
    const auto& z = d.depth.description;
    const auto& v = d.motionVectors.description;
    const Inputs now{d.renderSize.width, d.renderSize.height, d.flags, z.format, z.width, z.height, v.format, v.width, v.height,
                     d.motionVectorScale.x, d.motionVectorScale.y};
    std::lock_guard lock(inputsMutex);
    if (now == lastInputs || inputsLogged >= 50) return;  // tope: la resolución dinámica cambia sin parar
    lastInputs = now;
    ++inputsLogged;
    logLine("datos: render %ux%u, profundidad %ux%u formato %u%s, vectores %ux%u formato %u%s, escala %.3f x %.3f, opciones 0x%X",
            now.width, now.height, now.depthWidth, now.depthHeight, now.depthFormat, d.depth.resource ? "" : " (FALTA)", now.motionWidth,
            now.motionHeight, now.motionFormat, d.motionVectors.resource ? "" : " (FALTAN)", now.scaleX, now.scaleY, now.flags);
}

}  // namespace

extern "C" {

__declspec(dllexport) ffxReturnCode_t ffxCreateContext(ffxContext* context, ffxCreateContextDescHeader* desc, const ffxAllocationCallbacks*) {
    if (!context || !desc) return FFX_API_RETURN_ERROR_PARAMETER;
    if (desc->type == FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATIONSWAPCHAIN_FOR_HWND_DX12) {
        const auto* d = reinterpret_cast<const ffxCreateContextDescFrameGenerationSwapChainForHwndDX12*>(desc);
        if (!d->desc) return FFX_API_RETURN_ERROR_PARAMETER;
        return createSwapChain(context, d->dxgiFactory, d->gameQueue, d->hwnd, *d->desc, d->fullscreenDesc, d->swapchain);
    }
    if (desc->type == FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATIONSWAPCHAIN_NEW_DX12) {
        const auto* d = reinterpret_cast<const ffxCreateContextDescFrameGenerationSwapChainNewDX12*>(desc);
        if (!d->desc) return FFX_API_RETURN_ERROR_PARAMETER;
        const DXGI_SWAP_CHAIN_DESC& old = *d->desc;
        DXGI_SWAP_CHAIN_DESC1 one{};
        one.Width = old.BufferDesc.Width;
        one.Height = old.BufferDesc.Height;
        one.Format = old.BufferDesc.Format;
        one.SampleDesc = old.SampleDesc;
        one.BufferUsage = old.BufferUsage;
        one.BufferCount = old.BufferCount;
        one.SwapEffect = old.SwapEffect;
        one.Flags = old.Flags;
        const DXGI_SWAP_CHAIN_FULLSCREEN_DESC full{old.BufferDesc.RefreshRate, old.BufferDesc.ScanlineOrdering, old.BufferDesc.Scaling, FALSE};
        return createSwapChain(context, d->dxgiFactory, d->gameQueue, old.OutputWindow, one, old.Windowed ? nullptr : &full, d->swapchain);
    }
    if (desc->type == FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION) {
        const auto* d = reinterpret_cast<const ffxCreateContextDescFrameGeneration*>(desc);
        logLine("contexto de generación: render máximo %ux%u, pantalla %ux%u, opciones 0x%X", d->maxRenderSize.width, d->maxRenderSize.height,
                d->displaySize.width, d->displaySize.height, d->flags);
        *context = new Context;
        return FFX_API_RETURN_OK;
    }
    return FFX_API_RETURN_ERROR_UNKNOWN_DESCTYPE;
}

__declspec(dllexport) ffxReturnCode_t ffxDestroyContext(ffxContext* context, const ffxAllocationCallbacks*) {
    if (!context) return FFX_API_RETURN_ERROR_PARAMETER;
    const std::unique_ptr<Context> owned(static_cast<Context*>(*context));
    *context = nullptr;
    if (owned && owned->swapchain) owned->swapchain->shutdown();
    return FFX_API_RETURN_OK;
}

__declspec(dllexport) ffxReturnCode_t ffxConfigure(ffxContext*, const ffxConfigureDescHeader*) { return FFX_API_RETURN_OK; }

__declspec(dllexport) ffxReturnCode_t ffxDispatch(ffxContext*, const ffxDispatchDescHeader* desc) {
    if (desc && desc->type == FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE) {
        logInputs(*reinterpret_cast<const ffxDispatchDescFrameGenerationPrepare*>(desc));
    }
    return FFX_API_RETURN_OK;
}

__declspec(dllexport) ffxReturnCode_t ffxQuery(ffxContext*, ffxQueryDescHeader* desc) {
    if (!desc || desc->type != FFX_API_QUERY_DESC_TYPE_GET_VERSIONS) return FFX_API_RETURN_ERROR_UNKNOWN_DESCTYPE;
    auto* q = reinterpret_cast<ffxQueryDescGetVersions*>(desc);
    if (!q->outputCount) return FFX_API_RETURN_ERROR_PARAMETER;
    if (q->versionIds && q->versionNames && *q->outputCount) {
        q->versionIds[0] = 1;
        q->versionNames[0] = "0.1.0";
    }
    *q->outputCount = 1;
    return FFX_API_RETURN_OK;
}

}  // extern "C"
