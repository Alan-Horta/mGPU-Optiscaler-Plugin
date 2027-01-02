#include "application/frame_pipeline.h"

#include "common/errors.h"
#include "common/log.h"

#include <algorithm>

FramePipeline::FramePipeline(PipelineParts parts, std::function<void(unsigned)> onConsumed)
    : parts_(std::move(parts)), onConsumed_(std::move(onConsumed)), stats_(parts_.everySecond) {}

FramePipeline::~FramePipeline() {
    stop();
    // Las GPUs sueltan texturas y listas antes de destruirlas, en el orden en que pasa un frame.
    // Cada una por su lado: que falle una no deja a las otras a medias.
    const auto attempt = [](auto&& wait) {
        try {
            wait();
        } catch (const std::exception& e) {
            logLine("while stopping: %s", e.what());
        }
    };
    attempt([&] { parts_.transport->drain(); });
    attempt([&] { parts_.generator->drain(); });
    attempt([&] { parts_.presenter->drain(); });
    unsigned lost = sent_.reset();
    prepared_.reset([&](const Prepared& p) { lost += owed(p); });
    if (lost) onConsumed_(lost);
}

void FramePipeline::start() {
    if (presents_.joinable()) return;
    ResetEvent(stop_.get());
    stats_.restart();
    governor_.reset();
    gameInterval_ = blocked_ = late_ = step_ = 0;
    presents_ = std::thread([this] { run(L"mgpu-xefg presents", &FramePipeline::presentAll); });
    try {
        generates_ = std::thread([this] { run(L"mgpu-xefg generates", &FramePipeline::generateAll); });
    } catch (...) {
        stop();
        throw;
    }
}

void FramePipeline::stop() {
    if (!presents_.joinable()) return;
    SetEvent(stop_.get());
    if (generates_.joinable()) generates_.join();
    presents_.join();
}

void FramePipeline::run(const wchar_t* name, void (FramePipeline::*body)()) {
    SetThreadDescription(GetCurrentThread(), name);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    try {
        (this->*body)();
    } catch (const std::exception& e) {
        fail(e);
    }
}

void FramePipeline::fail(const std::exception& e) {
    logLine("ERROR, presenting stops: %s", e.what());
    failure_ = codeOf(e);
    SetEvent(stop_.get());  // el otro hilo tampoco sigue
    SetEvent(taken_.get());
    // Lo pendiente ya no saldrá: sin su permiso, el juego podría esperar para siempre.
    onConsumed_(static_cast<unsigned>(kSlots + kFrames));
}

// ---------------------------------------------------------- hilo del juego

bool FramePipeline::submit(const FramePacket& packet, UINT64 seq, const PresentMode& mode) {
    stats_.submitted();
    const auto acquired = sent_.acquire(parts_.transport->sent(), parts_.transport->released());
    countDropped(acquired.dropped);
    if (!acquired.slot) {
        stats_.skipped();
        onConsumed_(1);
        return false;
    }
    const bool withInputs = parts_.transport->send(*acquired.slot, packet, seq);
    if (withInputs) stats_.sentInputs();
    sent_.publish(*acquired.slot, seq, {mode, nowMs(), withInputs ? packet.inputs : std::nullopt});
    SetEvent(published_.get());
    return true;
}

void FramePipeline::waitTaken(UINT64 seq, DWORD timeoutMs) {
    // Un frame generado tarda casi un intervalo en estar listo: esperarlo bajaría a la mitad los fps del juego.
    if (generatingNow_) --seq;
    const ULONGLONG limit = GetTickCount64() + timeoutMs;
    while (lastTaken_ < seq && SUCCEEDED(failure_.load())) {
        const ULONGLONG t = GetTickCount64();
        if (t >= limit || WaitForSingleObject(taken_.get(), static_cast<DWORD>(limit - t)) != WAIT_OBJECT_0) return;
    }
}

void FramePipeline::countDropped(unsigned frames) {
    if (!frames) return;
    stats_.dropped(frames);
    onConsumed_(frames);
}

// ---------------------------------------------------------- hilo que genera

void FramePipeline::generateAll() {
    // Primero que haya un frame y dónde ponerlo, y al final se toma: así es el más nuevo.
    while (waitArrived()) {
        const auto frame = waitFreeFrame();
        if (!frame) return;
        if (const auto taken = sent_.takeNewest(parts_.transport->arrived(), preparations_ + 1)) prepare(*taken, *frame);
        else prepared_.cancel(*frame);
    }
}

// false si llegó stop.
bool FramePipeline::waitArrived() {
    for (;;) {
        stampReady();
        if (sent_.hasReady(parts_.transport->arrived())) return WaitForSingleObject(stop_.get(), 0) != WAIT_OBJECT_0;
        if (const UINT64 next = sent_.nextPending()) parts_.transport->notifyWhenArrived(next, arrived_.get());
        const HANDLE handles[] = {stop_.get(), readyToStamp_.get(), published_.get(), arrived_.get()};
        const DWORD result = WaitForMultipleObjects(4, handles, FALSE, INFINITE);
        if (result == WAIT_OBJECT_0) return false;
    }
}

// Apunta cuándo terminó cada imagen generada. Lo hace este hilo porque el que presenta puede estar ocupado
// con el anterior, y mirarlo tarde escondería cuánta espera sobra.
void FramePipeline::stampReady() {
    for (std::size_t i = 0; i < kFrames; ++i) {
        Generating& g = generating_[i];
        for (; g.next <= g.last && parts_.generator->isReady(g.value, g.next); ++g.next) {
            readyAt_[i][g.next] = nowMs();
            if (g.last && g.next == g.last && parts_.onGenerated && parts_.generator->finished() >= g.value) {
                // Genera y copia a la vez, pero lo que recibe y lo que regresa se reparten el mismo motor de copias: así
                // cuadra con los fps que aguanta una RX 6600 (tarea 033). En otras GPUs es una estimación.
                const double copies = parts_.transport->receiveMs(i) + parts_.generator->returnMs(i);
                parts_.onGenerated(g.last, parts_.generator->workMs(i), copies);
            }
        }
    }
}

// Vacío si llegó stop.
std::optional<std::size_t> FramePipeline::waitFreeFrame() {
    for (;;) {
        stampReady();
        // Interpolando, lo que no alcanza se pierde ya generado. Extrapolando el real no espera, y se perdería a medias: la
        // GPU haría imágenes que nadie verá mientras las del siguiente esperan. Como mucho, un frame en marcha y otro en cola.
        if (aheadNow_ && parts_.generator->finished() + 1 < preparations_) {
            if (WaitForSingleObject(stop_.get(), 1) == WAIT_OBJECT_0) return std::nullopt;
            continue;
        }
        unsigned lost = 0;
        const auto acquired = prepared_.acquire(parts_.generator->finished(), parts_.presenter->released(), [&](const Prepared& p) { lost += owed(p); });
        stats_.dropped(acquired.dropped);
        if (lost) onConsumed_(lost);
        if (acquired.slot) return acquired.slot;
        if (WaitForSingleObject(stop_.get(), 1) == WAIT_OBJECT_0) return std::nullopt;
    }
}

void FramePipeline::prepare(const SentRing::Taken& taken, std::size_t frame) {
    countDropped(taken.dropped);
    const UINT64 value = ++preparations_;
    const Sent& sent = taken.payload;
    const bool withInputs = parts_.transport->receive(taken.slot, taken.seq, frame, value) && sent.inputs;
    // Los vectores van del frame anterior del juego a este: si se perdió uno, no hay par.
    const bool follows = withInputs && lastWithInputs_ && taken.seq == lastWithInputs_ + 1;
    lastWithInputs_ = withInputs ? taken.seq : 0;
    Generation wanted = parts_.wanted ? parts_.wanted() : Generation{1};
    wanted.count = std::clamp(wanted.count, 1u, kMaxGenerated);
    const Generation made = parts_.generator->prepare(frame, withInputs ? &*sent.inputs : nullptr, follows, wanted, value);
    generatingNow_ = made.count > 0;
    aheadNow_ = made.count > 0 && made.ahead;
    for (auto& at : readyAt_[frame]) at = 0;
    generating_[frame] = {value, kRealImage, made.count};
    if (made.count && made.ahead) parts_.generator->notifyWhenReady(value, kRealImage, readyToStamp_.get());
    for (unsigned image = 1; image <= made.count; ++image) parts_.generator->notifyWhenReady(value, image, readyToStamp_.get());
    prepared_.publish(frame, value, {sent.mode, sent.submittedAt, taken.seq, made});
    SetEvent(readyToShow_.get());
    // Al generar, el frame tarda más en salir. Si el juego esperara a verlo, bajaría sus fps.
    if (made.count) onConsumed_(1);
}

// ---------------------------------------------------------- hilo que presenta

void FramePipeline::presentAll() {
    // Primero el turno y luego el frame: así sale el más nuevo que haya.
    while (waitTurn()) {
        const auto next = waitPrepared();
        if (!next) return;
        show(*next);
    }
}

// Vacío si llegó stop.
std::optional<FramePipeline::ToShow> FramePipeline::waitPrepared() {
    for (;;) {
        unsigned lost = 0;
        // Extrapolando basta con que haya llegado. Si alguno era de antes del cambio no importa: cada imagen se espera al mostrarla.
        const bool ahead = aheadNow_;
        if (const auto taken = prepared_.takeNewest(ahead ? parts_.generator->received() : parts_.generator->ready(), releases_ + 1, [&](const Prepared& p) { lost += owed(p); })) {
            ++releases_;
            return ToShow{*taken, lost};
        }
        if (const UINT64 next = prepared_.nextPending()) parts_.generator->notifyWhenReady(next, ahead ? kRealImage : 1, readyToShow_.get());
        const HANDLE handles[] = {stop_.get(), readyToShow_.get()};
        if (WaitForMultipleObjects(2, handles, FALSE, INFINITE) == WAIT_OBJECT_0) return std::nullopt;
    }
}

void FramePipeline::show(const ToShow& next) {
    const PreparedRing::Taken& taken = next.taken;
    const Prepared& frame = taken.payload;
    stats_.dropped(taken.dropped);
    lastTaken_ = frame.seq;
    SetEvent(taken_.get());
    pacing_.observe(frame.submittedAt, frame.seq);

    bool goOn = true;
    if (frame.generation.count) {
        goOn = showPaced(taken);
    } else {
        pacing_.restart();
        goOn = showReal(taken);
    }
    govern(frame, goOn);
    waitFinished(taken.seq);  // la GPU puede seguir leyendo el frame aunque ya se haya mostrado, y soltarlo permite reescribirlo
    if (frame.generation.count) observeReady(taken.slot, frame);
    parts_.presenter->release(releases_);
    if (const unsigned consumed = next.owed + owed(frame)) onConsumed_(consumed);
}

// Todas sus imágenes, en orden y a la misma distancia. false si llegó stop.
bool FramePipeline::showPaced(const PreparedRing::Taken& taken) {
    const Prepared& frame = taken.payload;
    const Generation& what = frame.generation;
    if (what.ahead != afterOf_.ahead) pacing_.reordered();
    const double stamp = readyAt_[taken.slot][what.imageAt(0)];
    const std::span<const double> after(after_, what == afterOf_ ? what.count + 1 : 0);
    const auto plan = pacing_.next(stamp > 0 ? stamp : nowMs(), what.count, after);
    if (!plan) return showReal(taken);
    for (unsigned position = 0; position <= what.count; ++position) {
        if (position > 0 && !waitTurn()) return false;
        if (position == what.count) {
            step_ = plan->step;
            late_ = nowMs() - plan->lastAt;
        }
        const unsigned image = what.imageAt(position);
        if (!timer_.waitUntil(plan->firstAt + plan->step * position, stop_.get()) || !waitImage(taken.seq, image)) return false;
        stats_.presented(frame.submittedAt, image != kRealImage, present(taken, image));
    }
    return true;
}

// En cuanto se pueda. false si llegó stop.
bool FramePipeline::showReal(const PreparedRing::Taken& taken) {
    if (!waitImage(taken.seq, kRealImage)) return false;
    stats_.presented(taken.payload.submittedAt, false, present(taken, kRealImage));
    return true;
}

bool FramePipeline::waitTurn() {
    const double start = nowMs();
    const bool goOn = parts_.presenter->waitTurn(stop_.get());
    blocked_ += nowMs() - start;
    return goOn;
}

bool FramePipeline::present(const PreparedRing::Taken& taken, unsigned image) {
    const double start = nowMs();
    const bool shown = parts_.presenter->present(taken.slot, image, taken.payload.mode);
    blocked_ += nowMs() - start;
    return shown;
}

void FramePipeline::govern(const Prepared& frame, bool complete) {
    if (frame.mode.sync != governedSync_) governor_.reset();
    governedSync_ = frame.mode.sync;
    const unsigned images = frame.generation.count + 1;
    if (complete && step_ > 0) governor_.observe({nowMs(), images, step_, late_, blocked_, pacing_.interval()});
    else governor_.pause();
    gameInterval_ = step_ > 0 ? governor_.interval(images) : 0;
    blocked_ = late_ = step_ = 0;
}

// La GPU que presenta no puede leer una imagen antes de que esté lista. false si llegó stop.
bool FramePipeline::waitImage(UINT64 value, unsigned image) {
    while (!parts_.generator->isReady(value, image)) {
        parts_.generator->notifyWhenReady(value, image, imageReady_.get());
        const HANDLE handles[] = {stop_.get(), imageReady_.get()};
        if (WaitForMultipleObjects(2, handles, FALSE, INFINITE) == WAIT_OBJECT_0) return false;
    }
    return true;
}

// Sin hacer caso a stop: son milisegundos.
void FramePipeline::waitFinished(UINT64 value) {
    while (parts_.generator->finished() < value) {
        parts_.generator->notifyWhenFinished(value, imageReady_.get());
        if (WaitForSingleObject(imageReady_.get(), 5000) != WAIT_OBJECT_0) throw HrError(HRESULT_FROM_WIN32(ERROR_TIMEOUT), "the generating GPU doesn't finish");
    }
}

// Con el frame ya terminado: cuándo quedó lista cada imagen, para el plan del siguiente.
void FramePipeline::observeReady(std::size_t frame, const Prepared& prepared) {
    const Generation& what = prepared.generation;
    // Si el otro hilo aún no apunta alguna es porque acaba de terminar. Saltársela sería no aprender justo de las que llegan tarde.
    const double now = nowMs();
    const auto readyAt = [&](unsigned image) {
        const double stamp = readyAt_[frame][image];
        return stamp > 0 ? stamp : now;
    };
    const auto at = [&](unsigned position) { return readyAt(what.imageAt(position)); };
    stats_.generatedReady(readyAt(1) - prepared.submittedAt);
    const bool same = what == afterOf_;
    for (unsigned position = 0; position <= what.count; ++position) {
        const double after = at(position) - at(0);
        after_[position] = same ? after_[position] + 0.1 * (after - after_[position]) : after;
    }
    afterOf_ = what;
}
