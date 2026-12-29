#include "application/frame_pipeline.h"

#include "common/errors.h"
#include "common/log.h"

FramePipeline::FramePipeline(std::unique_ptr<Transport> transport, Presenter& presenter, std::function<void(unsigned)> onConsumed)
    : transport_(std::move(transport)), presenter_(presenter), onConsumed_(std::move(onConsumed)) {}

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
    attempt([&] { transport_->drain(); });
    attempt([&] { presenter_.drain(); });
    if (const unsigned lost = ring_.reset()) onConsumed_(lost);
}

void FramePipeline::start() {
    if (thread_.joinable()) return;
    ResetEvent(stop_.get());
    stats_.restart();
    thread_ = std::thread([this] { run(); });
}

void FramePipeline::stop() {
    if (!thread_.joinable()) return;
    SetEvent(stop_.get());
    thread_.join();
}

// ---------------------------------------------------------- hilo del juego

bool FramePipeline::submit(const FramePacket& packet, UINT64 seq, const PresentMode& mode) {
    stats_.submitted();
    const auto acquired = ring_.acquire(transport_->sent(), transport_->released());
    if (acquired.dropped) {
        stats_.dropped(acquired.dropped);
        onConsumed_(acquired.dropped);
    }
    if (!acquired.slot) {
        stats_.skipped();
        onConsumed_(1);
        return false;
    }
    if (transport_->send(*acquired.slot, packet, seq)) stats_.sentInputs();
    ring_.publish(*acquired.slot, seq, {mode, PipelineStats::now()});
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

// ---------------------------------------------------------- hilo propio

void FramePipeline::run() {
    SetThreadDescription(GetCurrentThread(), L"mgpu-xefg presenta");
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    try {
        // Primero el turno y luego el frame: así sale el más nuevo que haya.
        while (presenter_.waitTurn(stop_.get())) {
            const auto taken = waitFrame();
            if (!taken) return;
            show(*taken);
        }
    } catch (const std::exception& e) {
        fail(e);
    }
}

// Vacío si llegó stop.
std::optional<FramePipeline::Ring::Taken> FramePipeline::waitFrame() {
    for (;;) {
        if (auto taken = ring_.takeNewest(transport_->arrived(), releases_ + 1)) {
            ++releases_;
            return taken;
        }
        if (const UINT64 next = ring_.nextPending()) transport_->notifyWhenArrived(next, arrived_.get());
        const HANDLE handles[] = {stop_.get(), published_.get(), arrived_.get()};
        if (WaitForMultipleObjects(3, handles, FALSE, INFINITE) == WAIT_OBJECT_0) return std::nullopt;
    }
}

void FramePipeline::show(const Ring::Taken& taken) {
    stats_.dropped(taken.dropped);
    lastTaken_ = taken.seq;
    SetEvent(taken_.get());

    transport_->receive(taken.slot, releases_);
    const bool shown = presenter_.present(taken.payload.mode);
    onConsumed_(taken.dropped + 1);
    stats_.presented(taken.payload.submittedAt, shown);
}

void FramePipeline::fail(const std::exception& e) {
    logLine("ERROR, se deja de presentar: %s", e.what());
    failure_ = codeOf(e);
    SetEvent(taken_.get());
    // Lo pendiente ya no saldrá: sin su permiso, el juego podría esperar para siempre.
    onConsumed_(static_cast<unsigned>(kSlots));
}
