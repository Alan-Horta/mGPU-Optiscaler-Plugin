#include "game_swapchain.h"

#include <algorithm>

namespace {

template <class F>
HRESULT guarded(const char* where, F&& body) {
    try {
        return body();
    } catch (const std::exception& e) {
        logLine("ERROR en %s: %s", where, e.what());
        const auto* hr = dynamic_cast<const HrError*>(&e);
        return hr ? hr->code() : E_FAIL;
    }
}

bool isWaitable(UINT flags) { return (flags & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT) != 0; }

// Una swapchain normal deja ver sus buffers con y sin sRGB.
std::vector<DXGI_FORMAT> viewFormats(DXGI_FORMAT format) {
    if (format == DXGI_FORMAT_R8G8B8A8_UNORM) return {format, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB};
    if (format == DXGI_FORMAT_B8G8R8A8_UNORM) return {format, DXGI_FORMAT_B8G8R8A8_UNORM_SRGB};
    return {};
}

}  // namespace

// ---------------------------------------------------------- permisos

LatencyCredits::LatencyCredits(UINT frames) : semaphore_(CreateSemaphoreW(nullptr, static_cast<LONG>(frames), DXGI_MAX_SWAP_CHAIN_BUFFERS, nullptr)), limit_(frames) {
    if (!semaphore_) throw HrError(HRESULT_FROM_WIN32(GetLastError()), "CreateSemaphore");
}

void LatencyCredits::setLimit(UINT frames) {
    unsigned added = 0;
    {
        std::lock_guard lock(mutex_);
        if (frames > limit_) added = frames - limit_;
        limit_ = frames;
    }
    release(added);
}

void LatencyCredits::release(unsigned frames) {
    std::lock_guard lock(mutex_);
    unsigned free = 0;
    while (WaitForSingleObject(semaphore_.get(), 0) == WAIT_OBJECT_0) ++free;
    if (const unsigned total = std::min(free + frames, limit_)) ReleaseSemaphore(semaphore_.get(), static_cast<LONG>(total), nullptr);
}

HANDLE LatencyCredits::duplicate() const {
    HANDLE copy = nullptr;
    const HANDLE self = GetCurrentProcess();
    return DuplicateHandle(self, semaphore_.get(), self, &copy, 0, FALSE, DUPLICATE_SAME_ACCESS) ? copy : nullptr;
}

// ---------------------------------------------------------- vida

GameSwapChain::GameSwapChain(IDXGIFactory* factory, ID3D12CommandQueue* gameQueue, HWND window, const DXGI_SWAP_CHAIN_DESC1& desc,
                             const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fullscreen)
    : gameQueue_(gameQueue), desc_(desc), maxLatency_(isWaitable(desc.Flags) ? 1u : 3u), credits_(maxLatency_) {
    HR(gameQueue->GetDevice(IID_PPV_ARGS(&gameDevice_)));
    HR(gameDevice_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&drawn_)));
    output_ = std::make_unique<SecondGpuOutput>(factory, gameDevice_->GetAdapterLuid(), window, desc, fullscreen);
    real_ = output_->swapchain();
    build();
}

GameSwapChain::~GameSwapChain() { shutdown(); }

void GameSwapChain::shutdown() {
    std::lock_guard lock(mutex_);
    if (!output_) return;
    pipeline_.reset();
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

ComPtr<ID3D12Resource> GameSwapChain::createBuffer(const D3D12_RESOURCE_DESC& desc) {
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    ComPtr<ID3D12Resource> image;
    const auto formats = viewFormats(desc.Format);
    D3D12_FEATURE_DATA_D3D12_OPTIONS12 options{};
    ComPtr<ID3D12Device10> device;
    if (!formats.empty() && SUCCEEDED(gameDevice_.As(&device)) &&
        SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS12, &options, sizeof(options))) &&
        options.RelaxedFormatCastingSupported) {
        D3D12_RESOURCE_DESC1 d{};
        d.Dimension = desc.Dimension;
        d.Width = desc.Width;
        d.Height = desc.Height;
        d.DepthOrArraySize = desc.DepthOrArraySize;
        d.MipLevels = desc.MipLevels;
        d.Format = desc.Format;
        d.SampleDesc = desc.SampleDesc;
        d.Flags = desc.Flags;
        if (SUCCEEDED(device->CreateCommittedResource3(&heap, D3D12_HEAP_FLAG_NONE, &d, D3D12_BARRIER_LAYOUT_COMMON, nullptr, nullptr,
                                                       static_cast<UINT32>(formats.size()), formats.data(), IID_PPV_ARGS(&image)))) {
            return image;
        }
    }
    if (!formats.empty()) logLine("AVISO: los buffers del juego no admiten vistas sRGB en este sistema");
    HR(gameDevice_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_PRESENT, nullptr, IID_PPV_ARGS(&image)));
    return image;
}

// Buffers y recorrido para el tamaño actual de la salida real.
void GameSwapChain::build() {
    DXGI_SWAP_CHAIN_DESC1 real{};
    HR(output_->swapchain()->GetDesc1(&real));
    desc_.Width = real.Width;
    desc_.Height = real.Height;
    desc_.Format = real.Format;

    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    rd.Width = desc_.Width;
    rd.Height = desc_.Height;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.Format = desc_.Format;
    rd.SampleDesc.Count = 1;
    rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    if (desc_.BufferUsage & DXGI_USAGE_UNORDERED_ACCESS) rd.Flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    std::vector<Buffer> buffers(desc_.BufferCount);
    for (Buffer& b : buffers) {
        b.image = createBuffer(rd);
        b.image->SetName(L"mgpu-xefg buffer del juego");
    }
    pipeline_ = std::make_unique<FramePipeline>(gameDevice_.Get(), *output_, rd.Width, rd.Height, rd.Format,
                                                [this](unsigned frames) { credits_.release(frames); });
    buffers_ = std::move(buffers);
    index_ = 0;
    lastSent_ = 0;
    if (!modeChanges_) pipeline_->start();
    logLine("juego: %u buffers de %ux%u, formato %d, opciones 0x%X", desc_.BufferCount, desc_.Width, desc_.Height, desc_.Format, desc_.Flags);
}

HRESULT GameSwapChain::GetBuffer(UINT i, REFIID id, void** out) {
    std::lock_guard lock(mutex_);
    return i < buffers_.size() ? buffers_[i].image->QueryInterface(id, out) : DXGI_ERROR_INVALID_CALL;
}

HRESULT GameSwapChain::ResizeBuffers(UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT flags) {
    std::lock_guard lock(mutex_);
    if (!output_) return DXGI_ERROR_INVALID_CALL;
    return guarded("ResizeBuffers", [&] {
        pipeline_.reset();  // para el hilo y vacía las dos GPUs
        // OptiScaler puede reusar esta swapchain para una nueva del juego, que espera sus permisos completos.
        credits_.refill();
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
    std::lock_guard lock(mutex_);
    if (!output_ || !pipeline_) return DXGI_ERROR_INVALID_CALL;
    if (flags & DXGI_PRESENT_TEST) return output_->swapchain()->Present(0, DXGI_PRESENT_TEST);
    if (const HRESULT failed = pipeline_->failure(); FAILED(failed)) {
        credits_.release(1);
        return failed;
    }
    const HRESULT result = guarded("Present", [&] {
        const UINT64 seq = ++frame_;
        HR(gameQueue_->Signal(drawn_.Get(), seq));
        // Con VSync el juego va al ritmo de la pantalla, como con una swapchain normal: no se envía
        // un frame hasta que tomen el anterior. Este ya se está dibujando mientras tanto.
        const bool changing = modeChanges_ != 0;  // otro hilo está cambiando la pantalla: este frame se pierde
        if (sync && !changing) pipeline_->waitTaken(lastSent_, 100);
        Buffer& current = buffers_[index_];
        const bool sent = !changing && pipeline_->submit(current.image.Get(), drawn_.Get(), seq, sync, flags);
        if (changing) credits_.release(1);
        if (sent) current.busyUntil = lastSent_ = seq;
        const UINT next = (index_ + 1) % static_cast<UINT>(buffers_.size());
        if (buffers_[next].busyUntil) HR(gameQueue_->Wait(pipeline_->copied(), buffers_[next].busyUntil));
        index_ = next;
        // El juego nunca se adelanta a su propia GPU más de lo que permitiría DXGI.
        const UINT64 ahead = maxLatency_;
        if (seq > ahead) waitDrawn(seq - ahead);
        return S_OK;
    });
    if (FAILED(result)) credits_.release(1);
    return result;
}

void GameSwapChain::waitDrawn(UINT64 seq) {
    if (completed(drawn_.Get()) >= seq) return;
    HR(drawn_->SetEventOnCompletion(seq, drawnEvent_.get()));
    WaitForSingleObject(drawnEvent_.get(), 1000);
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
