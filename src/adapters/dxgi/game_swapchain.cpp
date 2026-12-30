#include "adapters/dxgi/game_swapchain.h"

namespace {

bool isWaitable(UINT flags) { return (flags & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT) != 0; }

}  // namespace

// ---------------------------------------------------------- vida

GameSwapChain::GameSwapChain(std::shared_ptr<GameOutput> output, const DXGI_SWAP_CHAIN_DESC1& desc)
    : output_(std::move(output)), desc_(desc), maxLatency_(isWaitable(desc.Flags) ? 1u : 3u), credits_(maxLatency_) {
    build();
}

HRESULT GameSwapChain::QueryInterface(REFIID id, void** out) {
    if (!out) return E_POINTER;
    *out = nullptr;
    if (id != __uuidof(IUnknown) && id != __uuidof(IDXGIObject) && id != __uuidof(IDXGIDeviceSubObject) &&
        id != __uuidof(IDXGISwapChain) && id != __uuidof(IDXGISwapChain1) && id != __uuidof(IDXGISwapChain2) &&
        id != __uuidof(IDXGISwapChain3) && id != __uuidof(IDXGISwapChain4)) {
        return E_NOINTERFACE;
    }
    *out = static_cast<IDXGISwapChain4*>(this);
    AddRef();
    return S_OK;
}

ULONG GameSwapChain::Release() {
    const LONG left = InterlockedDecrement(&refs_);
    if (!left) delete this;
    return static_cast<ULONG>(left);
}

// ---------------------------------------------------------- buffers

// Buffers y recorrido para el tamaño actual de la salida real.
void GameSwapChain::build() {
    const DXGI_SWAP_CHAIN_DESC1 real = output_->desc();
    desc_.Width = real.Width;
    desc_.Height = real.Height;
    desc_.Format = real.Format;

    buffers_.create(output_->gameDevice(), desc_);
    try {
        output_->attach(buffers_.images(), [this](unsigned frames) { credits_.release(frames); });
    } catch (...) {
        guarded("soltar los buffers del juego", [&] {  // pudo fallar ya con el recorrido hecho, que los usa
            output_->detach();
            return S_OK;
        });
        buffers_.clear();
        throw;
    }
    logLine("juego: %u buffers de %ux%u, formato %d, opciones 0x%X", desc_.BufferCount, desc_.Width, desc_.Height, desc_.Format, desc_.Flags);
}

HRESULT GameSwapChain::GetBuffer(UINT i, REFIID id, void** out) {
    const auto lock = output_->lock();
    ID3D12Resource* const image = buffers_.image(i);
    return image ? image->QueryInterface(id, out) : DXGI_ERROR_INVALID_CALL;
}

HRESULT GameSwapChain::ResizeBuffers(UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT flags) {
    const auto lock = output_->lock();
    if (output_->isShutdown()) return DXGI_ERROR_INVALID_CALL;
    return guarded("ResizeBuffers", [&] {
        output_->detach();
        buffers_.clear();
        const HRESULT hr = output_->resize(w, h, f, flags);
        if (SUCCEEDED(hr)) {
            if (n) desc_.BufferCount = n;
            desc_.Flags = flags;
        }
        build();
        return hr;
    });
}

// ---------------------------------------------------------- Present

HRESULT GameSwapChain::show(UINT sync, UINT flags) {
    const auto lock = output_->lock();
    if (!output_->ready()) return DXGI_ERROR_INVALID_CALL;
    if (flags & DXGI_PRESENT_TEST) return forward([](auto* s) { return s->Present(0, DXGI_PRESENT_TEST); });
    if (const HRESULT failed = output_->failure(); FAILED(failed)) {
        credits_.release(1);
        return failed;
    }
    const HRESULT result = guarded("Present", [&] {
        if (const UINT64 seq = output_->show(buffers_.current(), {sync, flags})) buffers_.markSent(seq);
        if (const UINT64 busyUntil = buffers_.nextBusyUntil()) output_->holdGameUntilSent(busyUntil);
        buffers_.advance();
        output_->waitBehind(maxLatency_);
        return S_OK;
    });
    if (FAILED(result)) credits_.release(1);
    return result;
}

HRESULT GameSwapChain::showPaced(UINT sync, UINT flags) {
    const HRESULT hr = show(sync, flags);
    if (FAILED(hr) || flags & DXGI_PRESENT_TEST) return hr;
    return guarded("la espera del juego", [&] {
        output_->pace();
        return hr;
    });
}

// ---------------------------------------------------------- lo que ve el juego

HRESULT GameSwapChain::GetDesc(DXGI_SWAP_CHAIN_DESC* d) {
    const HRESULT hr = forward([&](auto* s) { return s->GetDesc(d); });
    if (FAILED(hr)) return hr;
    const auto lock = output_->lock();
    d->BufferCount = desc_.BufferCount;
    d->BufferUsage = desc_.BufferUsage;
    d->SwapEffect = desc_.SwapEffect;
    d->Flags = desc_.Flags;
    return hr;
}

HRESULT GameSwapChain::GetDesc1(DXGI_SWAP_CHAIN_DESC1* d) {
    if (!d) return DXGI_ERROR_INVALID_CALL;
    const auto lock = output_->lock();
    *d = desc_;
    return S_OK;
}

HRESULT GameSwapChain::SetFullscreenState(BOOL on, IDXGIOutput* o) {
    return output_->changeMode(on ? "pasar a pantalla completa" : "salir de pantalla completa", [&](auto* s) { return s->SetFullscreenState(on, o); });
}

HRESULT GameSwapChain::ResizeTarget(const DXGI_MODE_DESC* d) {
    return output_->changeMode("ResizeTarget", [&](auto* s) { return s->ResizeTarget(d); });
}

HRESULT GameSwapChain::GetLastPresentCount(UINT* n) {
    if (!n) return E_INVALIDARG;
    const auto lock = output_->lock();
    *n = static_cast<UINT>(output_->frames());
    return S_OK;
}

HRESULT GameSwapChain::SetMaximumFrameLatency(UINT n) {
    if (n == 0 || n > DXGI_MAX_SWAP_CHAIN_BUFFERS) return DXGI_ERROR_INVALID_CALL;
    const auto lock = output_->lock();
    if (!isWaitable(desc_.Flags)) return DXGI_ERROR_INVALID_CALL;
    maxLatency_ = n;
    credits_.setLimit(n);
    return S_OK;
}

HRESULT GameSwapChain::GetMaximumFrameLatency(UINT* n) {
    if (!n) return E_INVALIDARG;
    *n = maxLatency_;
    return S_OK;
}

HANDLE GameSwapChain::GetFrameLatencyWaitableObject() {
    const auto lock = output_->lock();
    return isWaitable(desc_.Flags) ? credits_.duplicate() : nullptr;
}

HRESULT GameSwapChain::SetColorSpace1(DXGI_COLOR_SPACE_TYPE c) {
    logLine("espacio de color %d", c);
    return forward([&](auto* s) { return s->SetColorSpace1(c); });
}
