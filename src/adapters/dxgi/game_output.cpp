#include "adapters/dxgi/game_output.h"

#include <algorithm>

GameOutput::GameOutput(std::unique_ptr<GameQueue> game, std::unique_ptr<InputCopier> copier, std::unique_ptr<SecondGpuOutput> output, PipelineFactory makePipeline)
    : game_(std::move(game)),
      copier_(std::move(copier)),
      makePipeline_(std::move(makePipeline)),
      inputs_(*copier_),
      output_(std::move(output)),
      real_(output_->swapchain()) {}

void GameOutput::shutdown() {
    std::lock_guard lock(mutex_);
    if (!output_) return;
    pipeline_.reset();
    guarded("closing", [&] {
        releaseInputs();
        return S_OK;
    });
    {
        std::lock_guard realLock(realMutex_);
        real_.Reset();
    }
    output_.reset();
    logLine("output closed after %llu frames", static_cast<unsigned long long>(frame_));
}

DXGI_SWAP_CHAIN_DESC1 GameOutput::desc() const {
    DXGI_SWAP_CHAIN_DESC1 d{};
    HR(output_->swapchain()->GetDesc1(&d));
    return d;
}

// ---------------------------------------------------------- buffers

void GameOutput::attach(const std::vector<ID3D12Resource*>& buffers, std::function<void(unsigned)> onConsumed) {
    const DXGI_SWAP_CHAIN_DESC1 d = desc();
    inputs_.reset({d.Width, d.Height}, d.Format);
    format_ = d.Format;
    onConsumed_ = std::move(onConsumed);
    pipeline_ = makePipeline_(*game_, buffers, inputs_, *output_, onConsumed_);
    lastSent_ = 0;
    if (!modeChanges_) pipeline_->start();
}

void GameOutput::detach() {
    pipeline_.reset();
    // Lo pendiente ya no va a salir. Además OptiScaler puede reusar una swapchain para una nueva del juego, que espera
    // sus permisos completos.
    if (onConsumed_) onConsumed_(DXGI_MAX_SWAP_CHAIN_BUFFERS);
    releaseInputs();
}

// Con el recorrido ya destruido. La lista que escribe las copias es del juego: hay que esperar a su cola.
void GameOutput::releaseInputs() {
    if (inputs_.created()) game_->drain();
    inputs_.reset({}, DXGI_FORMAT_UNKNOWN);
}

// ---------------------------------------------------------- cada frame

void GameOutput::captureInputs(const InputTextures& textures) {
    std::lock_guard lock(mutex_);
    if (!ready() || FAILED(failure())) return;
    guarded("the game's data", [&] {
        if (!inputs_.accept(textures)) return S_FALSE;
        if (const UINT64 busyUntil = inputs_.busyUntil()) pipeline_->holdGameUntilSent(busyUntil);
        inputs_.record(textures);
        return S_OK;
    });
}

UINT64 GameOutput::show(std::size_t buffer, const PresentMode& mode) {
    const UINT64 seq = ++frame_;
    FramePacket packet{buffer, inputs_.take()};
    if (packet.inputs) packet.inputs->color = encoding();
    game_->markDrawn(seq);
    if (modeChanges_) {  // otro hilo está cambiando la pantalla: este frame se pierde
        onConsumed_(1);
        return 0;
    }
    // Con VSync el juego va al ritmo de la pantalla, como con una swapchain normal: no se envía
    // un frame hasta que tomen el anterior. Este ya se está dibujando mientras tanto.
    if (mode.sync) pipeline_->waitTaken(lastSent_, 100);
    if (!pipeline_->submit(packet, seq, mode)) return 0;
    if (packet.inputs) inputs_.markSent(seq);
    lastSent_ = seq;
    return seq;
}

void GameOutput::waitBehind(UINT frames) {
    if (frame_ > frames) game_->waitDrawn(frame_ - frames);
}

void GameOutput::pace() {
    double until = 0;
    {
        std::lock_guard lock(mutex_);
        const double interval = pipeline_ ? pipeline_->gameInterval() : 0, now = nowMs();
        nextPresent_ = std::max(now, std::min(nextPresent_, now) + interval);
        if (interval > 0) until = nextPresent_;
    }
    if (!until) return;
    thread_local const PreciseTimer timer;  // uno por hilo: el juego puede presentar desde varios
    timer.waitUntil(until, nullptr);
}

// ---------------------------------------------------------- cambios de pantalla

HRESULT GameOutput::setColorSpace(DXGI_COLOR_SPACE_TYPE space) {
    const HRESULT hr = forward([&](auto* s) { return s->SetColorSpace1(space); });
    if (SUCCEEDED(hr)) colorSpace_ = space;
    return hr;
}

ColorEncoding GameOutput::encoding() const {
    if (format_ == DXGI_FORMAT_R16G16B16A16_FLOAT) return ColorEncoding::ScRgb;  // Windows no admite otra con este formato
    return colorSpace_ == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020 ? ColorEncoding::Pq : ColorEncoding::Srgb;
}

HRESULT GameOutput::changeMode(const char* name, const std::function<HRESULT(IDXGISwapChain4*)>& call) {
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
