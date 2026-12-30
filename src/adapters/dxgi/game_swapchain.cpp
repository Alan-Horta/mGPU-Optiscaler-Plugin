#include "adapters/dxgi/game_swapchain.h"

#include "common/errors.h"
#include "common/log.h"

#include <algorithm>

namespace {

template <class F>
HRESULT guarded(const char* where, F&& body) {
    try {
        return body();
    } catch (const std::exception& e) {
        logLine("ERROR en %s: %s", where, e.what());
        return codeOf(e);
    }
}

bool isWaitable(UINT flags) { return (flags & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT) != 0; }

}  // namespace

// ---------------------------------------------------------- vida

GameSwapChain::GameSwapChain(std::unique_ptr<GameQueue> game, std::unique_ptr<SecondGpuOutput> output, const DXGI_SWAP_CHAIN_DESC1& desc,
                             PipelineFactory makePipeline)
    : game_(std::move(game)),
      makePipeline_(std::move(makePipeline)),
      desc_(desc),
      maxLatency_(isWaitable(desc.Flags) ? 1u : 3u),
      credits_(maxLatency_),
      output_(std::move(output)),
      real_(output_->swapchain()) {
    build();
}

GameSwapChain::~GameSwapChain() { shutdown(); }

void GameSwapChain::shutdown() {
    std::lock_guard lock(mutex_);
    if (!output_) return;
    pipeline_.reset();
    guarded("cierre", [&] {
        releaseInputs();
        return S_OK;
    });
    {
        std::lock_guard realLock(realMutex_);
        real_.Reset();
    }
    output_.reset();
    logLine("salida cerrada tras %llu frames", static_cast<unsigned long long>(frame_));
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
    DXGI_SWAP_CHAIN_DESC1 real{};
    HR(output_->swapchain()->GetDesc1(&real));
    desc_.Width = real.Width;
    desc_.Height = real.Height;
    desc_.Format = real.Format;

    inputs_.reset({desc_.Width, desc_.Height}, desc_.Format);
    buffers_.create(game_->device(), desc_);
    try {
        pipeline_ = makePipeline_(*game_, buffers_, inputs_, *output_, [this](unsigned frames) { credits_.release(frames); });
    } catch (...) {
        buffers_.clear();
        throw;
    }
    lastSent_ = 0;
    if (!modeChanges_) pipeline_->start();
    logLine("juego: %u buffers de %ux%u, formato %d, opciones 0x%X", desc_.BufferCount, desc_.Width, desc_.Height, desc_.Format, desc_.Flags);
}

// Con el recorrido ya destruido. La lista que escribe las copias es del juego: hay que esperar a su cola.
void GameSwapChain::releaseInputs() {
    if (inputs_.created()) game_->drain();
    inputs_.reset({}, DXGI_FORMAT_UNKNOWN);
}

HRESULT GameSwapChain::GetBuffer(UINT i, REFIID id, void** out) {
    std::lock_guard lock(mutex_);
    ID3D12Resource* const image = buffers_.image(i);
    return image ? image->QueryInterface(id, out) : DXGI_ERROR_INVALID_CALL;
}

HRESULT GameSwapChain::ResizeBuffers(UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT flags) {
    std::lock_guard lock(mutex_);
    if (!output_) return DXGI_ERROR_INVALID_CALL;
    return guarded("ResizeBuffers", [&] {
        pipeline_.reset();  // para los hilos y vacía las dos GPUs
        // OptiScaler puede reusar esta swapchain para una nueva del juego, que espera sus permisos completos.
        credits_.refill();
        releaseInputs();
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

void GameSwapChain::captureInputs(const InputTextures& textures) {
    std::lock_guard lock(mutex_);
    if (!output_ || !pipeline_ || FAILED(pipeline_->failure())) return;
    guarded("los datos del juego", [&] {
        if (!inputs_.accept(game_->device(), textures)) return S_FALSE;
        if (const UINT64 busyUntil = inputs_.busyUntil()) pipeline_->holdGameUntilSent(busyUntil);
        inputs_.record(textures);
        return S_OK;
    });
}

HRESULT GameSwapChain::show(UINT sync, UINT flags) {
    std::lock_guard lock(mutex_);
    if (!output_ || !pipeline_) return DXGI_ERROR_INVALID_CALL;
    if (flags & DXGI_PRESENT_TEST) return output_->swapchain()->Present(0, DXGI_PRESENT_TEST);
    if (const HRESULT failed = pipeline_->failure(); FAILED(failed)) {
        credits_.release(1);
        return failed;
    }
    const HRESULT result = guarded("Present", [&] {
        const UINT64 seq = ++frame_;
        const FramePacket packet{buffers_.current(), inputs_.take()};
        game_->markDrawn(seq);
        // Con VSync el juego va al ritmo de la pantalla, como con una swapchain normal: no se envía
        // un frame hasta que tomen el anterior. Este ya se está dibujando mientras tanto.
        const bool changing = modeChanges_ != 0;  // otro hilo está cambiando la pantalla: este frame se pierde
        if (sync && !changing) pipeline_->waitTaken(lastSent_, 100);
        if (changing) credits_.release(1);
        else if (pipeline_->submit(packet, seq, {sync, flags})) {
            buffers_.markSent(seq);
            if (packet.inputs) inputs_.markSent(seq);
            lastSent_ = seq;
        }
        if (const UINT64 busyUntil = buffers_.nextBusyUntil()) pipeline_->holdGameUntilSent(busyUntil);
        buffers_.advance();
        // El juego nunca se adelanta a su propia GPU más de lo que permitiría DXGI.
        const UINT64 ahead = maxLatency_;
        if (seq > ahead) game_->waitDrawn(seq - ahead);
        return S_OK;
    });
    if (FAILED(result)) credits_.release(1);
    return result;
}

// La espera va al final: así el frame siguiente empieza con el ratón más reciente.
HRESULT GameSwapChain::showPaced(UINT sync, UINT flags) {
    const HRESULT hr = show(sync, flags);
    if (FAILED(hr) || flags & DXGI_PRESENT_TEST) return hr;
    double until = 0;
    {
        std::lock_guard lock(mutex_);
        const double interval = pipeline_ ? pipeline_->gameInterval() : 0, now = nowMs();
        nextPresent_ = std::max(now, std::min(nextPresent_, now) + interval);
        if (interval > 0) until = nextPresent_;
    }
    if (!until) return hr;
    return guarded("la espera del juego", [&] {
        thread_local const PreciseTimer timer;  // uno por hilo: el juego puede presentar desde varios
        timer.waitUntil(until, nullptr);
        return hr;
    });
}

// ---------------------------------------------------------- lo que ve el juego

HRESULT GameSwapChain::GetDesc(DXGI_SWAP_CHAIN_DESC* d) {
    const HRESULT hr = forward([&](auto* s) { return s->GetDesc(d); });
    if (FAILED(hr)) return hr;
    std::lock_guard lock(mutex_);
    d->BufferCount = desc_.BufferCount;
    d->BufferUsage = desc_.BufferUsage;
    d->SwapEffect = desc_.SwapEffect;
    d->Flags = desc_.Flags;
    return hr;
}

HRESULT GameSwapChain::GetDesc1(DXGI_SWAP_CHAIN_DESC1* d) {
    if (!d) return DXGI_ERROR_INVALID_CALL;
    std::lock_guard lock(mutex_);
    *d = desc_;
    return S_OK;
}

// El cambio de pantalla no puede cruzarse con un Present del otro hilo. Se hace sin el mutex:
// Windows avisa a la ventana antes de volver, y ella puede llamar aquí a ResizeBuffers.
template <class F>
HRESULT GameSwapChain::changeMode(const char* name, F&& call) {
    ComPtr<IDXGISwapChain4> real;
    {
        std::lock_guard lock(mutex_);
        if (!output_) return DXGI_ERROR_INVALID_CALL;
        ++modeChanges_;
        if (pipeline_) pipeline_->stop();
        real = output_->swapchain();
    }
    const HRESULT hr = call(real.Get());
    real.Reset();
    std::lock_guard lock(mutex_);
    logLine("%s -> 0x%08lX", name, static_cast<unsigned long>(hr));
    if (--modeChanges_ || !pipeline_) return hr;
    const HRESULT started = guarded(name, [&] {
        pipeline_->start();
        return S_OK;
    });
    return FAILED(started) ? started : hr;
}

HRESULT GameSwapChain::SetFullscreenState(BOOL on, IDXGIOutput* o) {
    return changeMode(on ? "pasar a pantalla completa" : "salir de pantalla completa", [&](auto* s) { return s->SetFullscreenState(on, o); });
}

HRESULT GameSwapChain::ResizeTarget(const DXGI_MODE_DESC* d) {
    return changeMode("ResizeTarget", [&](auto* s) { return s->ResizeTarget(d); });
}

HRESULT GameSwapChain::GetLastPresentCount(UINT* n) {
    if (!n) return E_INVALIDARG;
    std::lock_guard lock(mutex_);
    *n = static_cast<UINT>(frame_);
    return S_OK;
}

HRESULT GameSwapChain::SetMaximumFrameLatency(UINT n) {
    if (n == 0 || n > DXGI_MAX_SWAP_CHAIN_BUFFERS) return DXGI_ERROR_INVALID_CALL;
    std::lock_guard lock(mutex_);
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
    std::lock_guard lock(mutex_);
    return isWaitable(desc_.Flags) ? credits_.duplicate() : nullptr;
}

HRESULT GameSwapChain::SetColorSpace1(DXGI_COLOR_SPACE_TYPE c) {
    logLine("espacio de color %d", c);
    return forward([&](auto* s) { return s->SetColorSpace1(c); });
}
