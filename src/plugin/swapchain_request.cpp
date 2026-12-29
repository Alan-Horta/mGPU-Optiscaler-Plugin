#include "plugin/swapchain_request.h"

namespace {

std::optional<SwapChainRequest> complete(const SwapChainRequest& r) {
    if (!r.factory || !r.gameQueue || !r.window || !r.out) return std::nullopt;
    return r;
}

}  // namespace

std::optional<SwapChainRequest> SwapChainRequest::from(const ffxCreateContextDescFrameGenerationSwapChainForHwndDX12& d) {
    if (!d.desc) return std::nullopt;
    SwapChainRequest r{d.dxgiFactory, d.gameQueue, d.hwnd, *d.desc, std::nullopt, d.swapchain};
    if (d.fullscreenDesc) r.fullscreen = *d.fullscreenDesc;
    return complete(r);
}

std::optional<SwapChainRequest> SwapChainRequest::from(const ffxCreateContextDescFrameGenerationSwapChainNewDX12& d) {
    if (!d.desc) return std::nullopt;
    const DXGI_SWAP_CHAIN_DESC& old = *d.desc;
    SwapChainRequest r{d.dxgiFactory, d.gameQueue, old.OutputWindow, {}, std::nullopt, d.swapchain};
    r.desc.Width = old.BufferDesc.Width;
    r.desc.Height = old.BufferDesc.Height;
    r.desc.Format = old.BufferDesc.Format;
    r.desc.SampleDesc = old.SampleDesc;
    r.desc.BufferUsage = old.BufferUsage;
    r.desc.BufferCount = old.BufferCount;
    r.desc.SwapEffect = old.SwapEffect;
    r.desc.Flags = old.Flags;
    if (!old.Windowed) r.fullscreen = {old.BufferDesc.RefreshRate, old.BufferDesc.ScanlineOrdering, old.BufferDesc.Scaling, FALSE};
    return complete(r);
}
