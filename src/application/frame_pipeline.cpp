#include "frame_pipeline.h"

#include <algorithm>

namespace {

INT64 now() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}

double toMs(INT64 ticks) {
    static const double perMs = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return static_cast<double>(f.QuadPart) / 1000.0;
    }();
    return static_cast<double>(ticks) / perMs;
}

constexpr double kReportMs = 10'000.0;

}  // namespace

FramePipeline::FramePipeline(ID3D12Device* game, SecondGpuOutput& output, UINT64 width, UINT height, DXGI_FORMAT format,
                             std::function<void(unsigned)> onConsumed)
    : output_(output), transport_(game, output.device(), width, height, format), onConsumed_(std::move(onConsumed)) {}

FramePipeline::~FramePipeline() {
    stop();
    // Las dos GPUs sueltan texturas y listas antes de destruirlas.
    // Cada una por su lado: que falle una no deja a la otra a medias.
    const auto attempt = [](auto&& wait) {
        try {
            wait();
        } catch (const std::exception& e) {
            logLine("al parar: %s", e.what());
        }
    };
    attempt([&] { transport_.drainCopies(); });
    attempt([&] { output_.drainQueue(); });
    if (const unsigned lost = ring_.reset()) onConsumed_(lost);
}

void FramePipeline::start() {
    if (thread_.joinable()) return;
    ResetEvent(stop_.get());
    stats_ = {};
    thread_ = std::thread([this] { run(); });
}

void FramePipeline::stop() {
    if (!thread_.joinable()) return;
    SetEvent(stop_.get());
    thread_.join();
}

bool FramePipeline::submit(ID3D12Resource* image, ID3D12Fence* drawn, UINT64 seq, UINT sync, UINT flags) {
    ++submitted_;
    const auto acquired = ring_.acquire(completed(transport_.readyOnGame()), completed(transport_.released()));
    if (acquired.dropped) {
        dropped_ += acquired.dropped;
        onConsumed_(acquired.dropped);
    }
    if (!acquired.slot) {
        ++skipped_;
        onConsumed_(1);
        return false;
    }
    transport_.send(static_cast<UINT>(*acquired.slot), image, drawn, seq);
    ring_.publish(*acquired.slot, seq, {sync, flags, now()});
    SetEvent(published_.get());
    return true;
}

void FramePipeline::waitTaken(UINT64 seq, DWORD timeoutMs) {
    const ULONGLONG limit = GetTickCount64() + timeoutMs;
    while (lastTaken_ < seq && SUCCEEDED(failure_.load())) {
        const ULONGLONG t = GetTickCount64();
        if (t >= limit || WaitForSingleObject(taken_.get(), static_cast<DWORD>(limit - t)) != WAIT_OBJECT_0) return;
    }
}

void FramePipeline::run() {
    SetThreadDescription(GetCurrentThread(), L"mgpu-xefg presenta");
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    try {
        for (;;) {
            // Primero el turno y luego el frame: así sale el más nuevo que haya.
            if (!output_.waitTurn(stop_.get())) return;
            auto taken = ring_.takeNewest(completed(transport_.readyOnOutput()), releases_ + 1);
            while (!taken) {
                if (const UINT64 next = ring_.nextPending()) HR(transport_.readyOnOutput()->SetEventOnCompletion(next, progress_.get()));
                const HANDLE handles[] = {stop_.get(), published_.get(), progress_.get()};
                if (WaitForMultipleObjects(3, handles, FALSE, INFINITE) == WAIT_OBJECT_0) return;
                taken = ring_.takeNewest(completed(transport_.readyOnOutput()), releases_ + 1);
            }
            ++releases_;
            dropped_ += taken->dropped;
            lastTaken_ = taken->seq;
            SetEvent(taken_.get());

            transport_.receive(static_cast<UINT>(taken->slot), output_.queue(), output_.backbuffer(), releases_);
            const HRESULT hr = output_.present(taken->payload.sync, taken->payload.flags);
            onConsumed_(taken->dropped + 1);
            // Mientras el juego no ajuste los buffers tras un cambio de pantalla, Present se niega.
            if (FAILED(hr) && hr != DXGI_ERROR_INVALID_CALL) check(hr, "Present en la segunda GPU");
            report(taken->payload, hr);
        }
    } catch (const std::exception& e) {
        logLine("ERROR, se deja de presentar: %s", e.what());
        const auto* hr = dynamic_cast<const HrError*>(&e);
        failure_ = hr ? hr->code() : E_FAIL;
        SetEvent(taken_.get());
        // Lo pendiente ya no saldrá: sin su permiso, el juego podría esperar para siempre.
        onConsumed_(ColorTransport::kSlots);
    }
}

void FramePipeline::report(const Frame& frame, HRESULT result) {
    const INT64 t = now();
    if (!stats_.since) stats_.since = t;
    if (FAILED(result)) ++stats_.failed;
    else ++stats_.shown;
    const INT64 latency = t - frame.submittedAt;
    stats_.latencySum += latency;
    stats_.latencyMax = std::max(stats_.latencyMax, latency);
    if (stats_.lastPresent) stats_.gapMax = std::max(stats_.gapMax, t - stats_.lastPresent);
    stats_.lastPresent = t;
    const double ms = toMs(t - stats_.since);
    if (ms < kReportMs) return;
    const unsigned total = stats_.shown + stats_.failed;
    logLine("juego %.1f fps, pantalla %.1f fps, descartados %u, sin sitio %u, rechazados %u, espera media %.2f ms, máxima %.2f, "
            "mayor hueco %.1f ms",
            submitted_.exchange(0) * 1000.0 / ms, stats_.shown * 1000.0 / ms, dropped_.exchange(0), skipped_.exchange(0),
            stats_.failed, toMs(stats_.latencySum) / total, toMs(stats_.latencyMax), toMs(stats_.gapMax));
    stats_ = {t, t, 0, 0, 0, 0, 0};
}
