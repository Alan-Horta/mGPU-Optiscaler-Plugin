// El recorrido completo de los frames con una GPU y una pantalla falsas.
#include "application/frame_pipeline.h"
#include "application/limit_test.h"

#if defined(__d3d12_h__) || defined(__dxgi_h__)
#error "el flujo no debe conocer D3D12 ni DXGI"
#endif

#include "common/clock.h"
#include "common/errors.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {

int failures = 0;
void expect(bool ok, const char* what) {
    if (!ok) ++failures;
    std::printf("%s  %s\n", ok ? "bien" : "MAL ", what);
}

template <class F>
bool soon(F&& condition) {
    const ULONGLONG limit = GetTickCount64() + 2000;
    while (!condition()) {
        if (GetTickCount64() > limit) return false;
        Sleep(1);
    }
    return true;
}

// Lo que pasó, visto desde fuera. Vive más que el recorrido.
struct Record {
    std::mutex mutex;
    std::vector<UINT64> shown;      // reales
    std::vector<UINT64> generated;  // el que va antes de cada uno
    std::vector<double> times;      // de todos, en orden
    std::vector<std::pair<UINT64, unsigned>> order;  // igual: qué frame y qué imagen
    UINT64 frames[FramePipeline::kFrames] = {};
    std::atomic<int> drains = 0;
    std::atomic<bool> refuse = false;
    std::atomic<HRESULT> answer = S_OK;
    PresentMode mode;
    std::atomic<UINT64> heldUntil = 0;
    std::atomic<unsigned> consumed = 0, early = 0, wanted = 1;
    std::atomic<bool> ahead = false;
    // El fence del generador falso: kMaxGenerated valores por frame.
    std::atomic<UINT64> values[FramePipeline::kFrames] = {}, signal = 0;
    static UINT64 signalOf(UINT64 value, unsigned image) { return (value - 1) * kMaxGenerated + image; }
    static UINT64 lastSignalOf(UINT64 value) { return value * kMaxGenerated; }
    bool finished(std::size_t frame) const { return signal >= lastSignalOf(values[frame]); }
    bool ready(std::size_t frame, unsigned image) const { return image == kRealImage || signal >= signalOf(values[frame], image); }

    std::size_t count() {
        std::lock_guard lock(mutex);
        return shown.size();
    }
};

class FakeTransport final : public Transport {
public:
    FakeTransport(Record& r, bool instant) : r_(r), instant_(instant) {}

    bool send(std::size_t slot, const FramePacket& packet, std::uint64_t seq) override {
        frames_[slot] = seq;
        if (instant_) arrive(seq);
        return packet.inputs.has_value();
    }
    double receiveMs(std::size_t) const override { return received; }
    std::atomic<double> received = 0;
    std::uint64_t sent() const override { return arrived_; }
    std::uint64_t released() const override { return released_; }
    void holdGameUntilSent(std::uint64_t seq) override { r_.heldUntil = seq; }
    std::uint64_t arrived() const override { return arrived_; }
    void notifyWhenArrived(std::uint64_t seq, HANDLE event) override {
        std::lock_guard lock(mutex_);
        if (arrived_ >= seq) SetEvent(event);
        else waiting_ = event, waitingFor_ = seq;
    }
    bool receive(std::size_t slot, std::uint64_t, std::size_t frame, std::uint64_t value) override {
        std::lock_guard lock(r_.mutex);
        // El frame se reescribe: nadie debe estar leyéndolo.
        if (r_.values[frame] && !r_.finished(frame)) ++r_.early;
        r_.frames[frame] = frames_[slot];
        released_ = value;
        return true;
    }
    void drain() override {
        ++r_.drains;
        throw HrError(E_FAIL, "GPU falsa perdida");  // la otra tiene que vaciarse igual
    }

    void arrive(std::uint64_t seq) {
        std::lock_guard lock(mutex_);
        arrived_ = seq;
        if (waiting_ && seq >= waitingFor_) SetEvent(std::exchange(waiting_, nullptr));
    }

private:
    Record& r_;
    const bool instant_;
    std::mutex mutex_;
    std::atomic<std::uint64_t> arrived_ = 0, released_ = 0;
    std::atomic<std::uint64_t> frames_[FramePipeline::kSlots] = {};
    HANDLE waiting_ = nullptr;
    std::uint64_t waitingFor_ = 0;
};

// Genera si hay un par, y tarda lo que se le pida.
class FakeGenerator final : public Generator {
public:
    explicit FakeGenerator(Record& r) : r_(r), worker_([this] { work(); }) {}
    ~FakeGenerator() override {
        SetEvent(stop_.get());
        worker_.join();
    }
    Generation prepare(std::size_t frame, const FrameInputs* inputs, bool follows, Generation asked, std::uint64_t value) override {
        const unsigned wanted = asked.count, generated = inputs && follows ? wanted : 0;
        r_.values[frame] = value;
        std::lock_guard lock(mutex_);
        received_ = value;
        std::erase_if(waitingReal_, [&](const auto& w) { return w.first <= value && SetEvent(w.second); });
        // Sin par también trabaja, y lee el frame hasta terminar.
        const unsigned images = inputs && (generated || wanted > 1) ? wanted : 0;
        if (images && ms > 0) {
            // Uno a la vez, como la GPU.
            for (unsigned image = 1; image <= images; ++image) {
                lastEnd_ = std::max(lastEnd_, nowMs()) + ms;
                jobs_.push_back({image < images ? signalOf(value, image) : Record::lastSignalOf(value), lastEnd_});
            }
            SetEvent(wake_.get());
        } else {
            finish(Record::lastSignalOf(value));
        }
        return generated ? asked : Generation{};
    }
    std::uint64_t received() const override { return received_; }
    std::uint64_t ready() const override { return (ready_ + kMaxGenerated - 1) / kMaxGenerated; }
    std::uint64_t finished() const override { return ready_ / kMaxGenerated; }
    bool isReady(std::uint64_t value, unsigned image) const override { return image == kRealImage ? received_ >= value : ready_ >= signalOf(value, image); }
    void notifyWhenReady(std::uint64_t value, unsigned image, HANDLE event) override {
        std::lock_guard lock(mutex_);
        if (isReady(value, image)) SetEvent(event);
        else if (image == kRealImage) waitingReal_.push_back({value, event});
        else waiting_.push_back({signalOf(value, image), event});
    }
    void notifyWhenFinished(std::uint64_t value, HANDLE event) override {
        std::lock_guard lock(mutex_);
        if (finished() >= value) SetEvent(event);
        else waiting_.push_back({Record::lastSignalOf(value), event});
    }
    double workMs(std::size_t) const override { return ms; }
    double returnMs(std::size_t) const override { return returned; }
    void drain() override { ++r_.drains; }

    std::atomic<double> ms = 0, returned = 0;

private:
    static std::uint64_t signalOf(std::uint64_t value, unsigned image) { return Record::signalOf(value, image); }
    void finish(std::uint64_t value) {
        r_.signal = ready_ = value;
        std::erase_if(waiting_, [&](const auto& w) { return w.first <= value && SetEvent(w.second); });
    }
    void work() {
        const HANDLE handles[] = {stop_.get(), wake_.get()};
        while (WaitForMultipleObjects(2, handles, FALSE, INFINITE) != WAIT_OBJECT_0) {
            for (;;) {
                std::pair<std::uint64_t, double> job;
                {
                    std::lock_guard lock(mutex_);
                    if (jobs_.empty()) break;
                    job = jobs_.front();
                    jobs_.erase(jobs_.begin());
                }
                if (!timer_.waitUntil(job.second, stop_.get())) return;
                std::lock_guard lock(mutex_);
                finish(job.first);
            }
        }
    }
    Record& r_;
    std::mutex mutex_;
    std::vector<std::pair<std::uint64_t, double>> jobs_;
    std::vector<std::pair<std::uint64_t, HANDLE>> waiting_, waitingReal_;
    double lastEnd_ = 0;
    std::atomic<std::uint64_t> ready_ = 0, received_ = 0;
    const PreciseTimer timer_;
    const Handle stop_ = makeEvent(true), wake_ = makeEvent(false);
    std::thread worker_;
};

class FakePresenter final : public Presenter {
public:
    FakePresenter(Record& r, HANDLE turns) : r_(r), turns_(turns) {}

    bool waitTurn(HANDLE stop) override {
        const HANDLE handles[] = {stop, turns_};
        return WaitForMultipleObjects(2, handles, FALSE, INFINITE) != WAIT_OBJECT_0;
    }
    bool present(std::size_t frame, unsigned image, const PresentMode& mode) override {
        std::lock_guard lock(r_.mutex);
        r_.mode = mode;
        if (r_.refuse) return false;
        check(r_.answer, "Present falso");
        // Con una GPU de verdad sería leer una imagen a medio hacer.
        if (!r_.ready(frame, image)) ++r_.early;
        (image == kRealImage ? r_.shown : r_.generated).push_back(r_.frames[frame]);
        r_.times.push_back(nowMs());
        r_.order.push_back({r_.frames[frame], image});
        return true;
    }
    void release(std::uint64_t value) override { released_ = value; }
    std::uint64_t released() const override { return released_; }
    void drain() override { ++r_.drains; }

private:
    Record& r_;
    const HANDLE turns_;
    std::atomic<std::uint64_t> released_ = 0;
};

struct Bench {
    explicit Bench(bool instant, LONG mostTurns = 1000) : turns(CreateSemaphoreW(nullptr, 0, mostTurns, nullptr)) {
        auto t = std::make_unique<FakeTransport>(record, instant);
        transport = t.get();
        auto g = std::make_unique<FakeGenerator>(record);
        generator = g.get();
        PipelineParts parts{std::move(t), std::move(g), std::make_unique<FakePresenter>(record, turns.get()), [this] { return Generation{test.wanted(record.wanted), record.ahead}; }, [this](unsigned n, double work, double copies) { test.observe(n, work * n, copies * n); }, {}};
        pipeline = std::make_unique<FramePipeline>(std::move(parts), [this](unsigned n) { record.consumed += n; });
    }
    void giveTurns(LONG n) { ReleaseSemaphore(turns.get(), n, nullptr); }
    // Entrega frames con datos al ritmo pedido.
    void play(UINT64 first, UINT64 last, double interval) {
        const PreciseTimer timer;
        const double start = nowMs();
        for (UINT64 seq = first; seq <= last; ++seq) {
            timer.waitUntil(start + static_cast<double>(seq - first) * interval, nullptr);
            pipeline->submit({0, FrameInputs{}}, seq, {});
        }
    }
    Record record;
    LimitTest test;
    const Handle turns;
    FakeTransport* transport;
    FakeGenerator* generator;
    std::unique_ptr<FramePipeline> pipeline;
};

}  // namespace

int main() {
    {
        Bench b(true);
        b.pipeline->start();
        b.giveTurns(100);
        bool all = true;
        for (UINT64 seq = 1; seq <= 20; ++seq) {
            all = b.pipeline->submit({static_cast<std::size_t>(seq % 3), {}}, seq, {}) && soon([&] { return b.record.count() == seq; }) && all;
        }
        std::vector<UINT64> wanted;
        for (UINT64 seq = 1; seq <= 20; ++seq) wanted.push_back(seq);
        expect(all && b.record.shown == wanted, "con pantalla libre salen todos y en orden");
        expect(soon([&] { return b.record.consumed == 20; }), "y devuelve un permiso por frame");
    }
    {
        Bench b(true);
        b.pipeline->start();
        for (UINT64 seq = 1; seq <= 3; ++seq) b.pipeline->submit({0, {}}, seq, {});
        b.giveTurns(1);
        expect(soon([&] { return b.record.consumed == 3; }) && b.record.shown == std::vector<UINT64>{3}, "pantalla lenta: sale el más nuevo y los viejos se pierden");
    }
    {
        Bench b(false);
        b.pipeline->start();
        b.giveTurns(10);
        for (UINT64 seq = 1; seq <= 3; ++seq) b.pipeline->submit({0, {}}, seq, {});
        expect(!b.pipeline->submit({0, {}}, 4, {}) && b.record.consumed == 1, "GPUs ocupadas: descarta sin detener al juego");
        Sleep(20);
        expect(b.record.count() == 0, "no presenta lo que no ha llegado");
        b.transport->arrive(1);
        expect(soon([&] { return b.record.count() == 1; }) && b.record.shown[0] == 1, "y al llegar lo presenta");
    }
    {
        Bench b(true);
        b.pipeline->submit({0, {}}, 1, {});
        b.pipeline->start();
        b.pipeline->stop();
        expect(b.record.count() == 0 && b.record.consumed == 0, "parar conserva lo pendiente");
        b.pipeline->start();
        b.giveTurns(1);
        expect(soon([&] { return b.record.count() == 1; }), "y al seguir sale");
        b.pipeline->submit({0, {}}, 2, {});
        b.pipeline.reset();
        expect(b.record.consumed == 2, "al destruirse devuelve lo que no salió");
        expect(b.record.drains == 3, "y espera a todas las colas aunque una falle");
    }
    {
        Bench b(true);
        b.pipeline->start();
        b.record.refuse = true;
        b.giveTurns(1);
        b.pipeline->submit({0, {}}, 1, {});
        expect(soon([&] { return b.record.consumed == 1; }) && b.pipeline->failure() == S_OK, "un Present negado por cambio de pantalla no lo detiene");
        b.record.refuse = false;
        b.giveTurns(1);
        b.pipeline->submit({0, {}}, 2, {});
        expect(soon([&] { return b.record.count() == 1; }), "y el siguiente sale");
        b.record.answer = E_ABORT;
        b.giveTurns(1);
        b.pipeline->submit({0, {}}, 3, {});
        expect(soon([&] { return b.record.consumed == 2 + FramePipeline::kSlots + FramePipeline::kFrames; }) && b.pipeline->failure() == E_ABORT,
               "si se pierde la GPU, avisa y suelta todos los permisos");
        const ULONGLONG before = GetTickCount64();
        b.pipeline->waitTaken(99, 5000);
        expect(GetTickCount64() - before < 1000, "y el juego no se queda esperando");
    }
    {
        Bench b(true);
        b.pipeline->start();
        std::thread turn([&] {
            Sleep(50);
            b.giveTurns(1);
        });
        const ULONGLONG before = GetTickCount64();
        b.pipeline->submit({0, {}}, 1, {1, 512});
        b.pipeline->waitTaken(1, 5000);
        const ULONGLONG waited = GetTickCount64() - before;
        turn.join();
        expect(waited >= 30 && waited < 2000, "con VSync el juego espera hasta que toman su frame");
        expect(soon([&] { return b.record.count() == 1; }) && b.record.mode.sync == 1 && b.record.mode.flags == 512, "y el modo de Present llega intacto");
        b.pipeline->holdGameUntilSent(7);
        expect(b.record.heldUntil == 7, "la espera de la GPU del juego llega al transporte");
    }
    {
        Bench b(true);
        b.generator->ms = 8;
        b.pipeline->start();
        b.giveTurns(1000);
        b.play(1, 120, 1000.0 / 60);
        soon([&] { return b.record.count() == 120; });
        expect(b.record.count() == 120 && b.record.generated.size() == 119, "generando salen todos los reales y uno antes de cada uno");
        bool ordered = true;
        for (std::size_t i = 0; i < b.record.generated.size(); ++i) ordered = ordered && b.record.generated[i] == i + 2;
        expect(ordered && b.record.consumed == 120, "en orden, y con un permiso por frame del juego");
        double sum = 0, squares = 0;
        const std::vector<double>& t = b.record.times;
        const std::size_t from = 60;
        for (std::size_t i = from; i < t.size(); ++i) {
            const double off = t[i] - t[i - 1] - 1000.0 / 120;
            sum += off;
            squares += off * off;
        }
        const double n = static_cast<double>(t.size() - from), deviation = std::sqrt(squares / n);
        std::printf("      separación media %.2f ms, desviación %.2f ms\n", 1000.0 / 120 + sum / n, deviation);
        expect(deviation < 1, "a ritmo parejo");
    }
    {
        Bench b(true);
        b.pipeline->start();
        b.giveTurns(1000);
        b.play(1, 5, 10);
        soon([&] { return b.record.count() == 5; });
        const std::size_t before = b.record.generated.size();
        b.play(7, 7, 10);  // falta el 6
        soon([&] { return b.record.count() == 6; });
        expect(before == 4 && b.record.generated.size() == before, "si falta un frame no inventa el de en medio");
        b.pipeline->submit({0, {}}, 8, {});
        soon([&] { return b.record.count() == 7; });
        b.play(9, 10, 10);
        soon([&] { return b.record.count() == 9; });
        expect(b.record.generated == std::vector<UINT64>{2, 3, 4, 5, 10}, "tras un menú vuelve a generar desde el segundo frame");
    }
    {
        Bench b(true);
        b.generator->ms = 7.5;
        b.record.wanted = 2;
        b.pipeline->start();
        b.giveTurns(1000);
        b.play(1, 90, 25);
        soon([&] { return b.record.count() == 90; });
        expect(b.record.count() == 90 && b.record.generated.size() == 2 * 89 && b.record.consumed == 90, "3x: salen todos los reales y dos antes de cada uno");
        bool ordered = true;
        for (std::size_t i = 0; i < b.record.generated.size(); ++i) ordered = ordered && b.record.generated[i] == i / 2 + 2;
        double worst = 0, squares = 0;
        const std::vector<double>& t = b.record.times;
        for (std::size_t i = 90; i < t.size(); ++i) {
            const double off = t[i] - t[i - 1] - 25.0 / 3;
            worst = std::max(worst, std::abs(off));
            squares += off * off;
        }
        const double deviation = std::sqrt(squares / static_cast<double>(t.size() - 90));
        std::printf("      3x a 40 fps: desviación %.2f ms, peor %.2f\n", deviation, worst);
        expect(ordered && deviation < 1, "en orden y a ritmo parejo");
        b.record.wanted = 1;
        b.play(91, 120, 25);
        soon([&] { return b.record.count() == 120; });
        expect(b.record.count() == 120 && b.record.generated.size() == 2 * 89 + 30, "y se puede volver a 2x sin perder nada");
        b.record.wanted = 2;
        b.generator->ms = 14;  // dos no caben en 25 ms
        b.play(121, 180, 25);
        soon([&] { return b.record.shown.back() == 180; });
        std::printf("      3x sin alcanzar: %zu reales de 60\n", b.record.count() - 120);
        expect(b.record.early == 0, "nunca se muestra una imagen sin terminar");
        expect(soon([&] { return b.record.consumed == 180; }), "ni se pierden permisos");
        // Parar a media generación, y seguir. El 200 no sigue al 180: no hay par.
        for (UINT64 seq = 200; seq < 240; seq += 4) {
            b.play(seq, seq + 3, 15);
            b.pipeline->stop();
            b.pipeline->start();
        }
        soon([&] { return b.record.consumed == 220; });
        expect(b.record.early == 0, "ni al parar o descartar se toca un frame en uso");
    }
    // La salida acepta una imagen cada 1000/144 ms, como con VSync o un limitador, y el juego obedece.
    for (unsigned generated : {1u, 3u}) {
        Bench b(true, 1);  // una pantalla no guarda turnos
        b.generator->ms = 3;
        b.record.wanted = generated;
        b.pipeline->start();
        std::atomic<bool> done = false;
        std::thread screen([&] {
            const PreciseTimer timer;
            for (double at = nowMs(); !done; at += 1000.0 / 144) {
                timer.waitUntil(at, nullptr);
                ReleaseSemaphore(b.turns.get(), 1, nullptr);
            }
        });
        const double own = 1000.0 / (generated == 1 ? 90 : 45);  // sin freno pediría 180 imágenes
        const PreciseTimer timer;
        double next = nowMs();
        UINT64 half = 0;
        for (UINT64 seq = 1; seq <= 500; ++seq) {
            b.play(seq, seq, 0);
            next = std::max(nowMs(), next + std::max(own, b.pipeline->gameInterval()));
            timer.waitUntil(next, nullptr);
            if (seq == 200) half = b.record.count();
        }
        soon([&] { return !b.record.shown.empty() && b.record.shown.back() == 500; });
        done = true;
        screen.join();
        const std::size_t shown = b.record.count() - half;
        std::printf("      salida a 144 en %ux: %zu reales de los últimos 300, juego a %.1f fps\n", generated + 1, shown, 1000 / b.pipeline->gameInterval());
        expect(shown >= 298, "si la salida es lenta, frena al juego y no pierde frames");
    }
    for (unsigned generated = 3; generated <= kMaxGenerated; ++generated) {
        Bench b(true);
        b.generator->ms = 3;
        b.record.wanted = generated;
        b.pipeline->start();
        b.giveTurns(1000);
        b.play(1, 60, 25);
        soon([&] { return b.record.count() == 60; });
        bool ordered = b.record.generated.size() == std::size_t{59} * generated;
        for (std::size_t i = 0; i < b.record.generated.size(); ++i) ordered = ordered && b.record.generated[i] == i / generated + 2;
        const std::vector<double>& t = b.record.times;
        double squares = 0;
        for (std::size_t i = 60; i < t.size(); ++i) squares += std::pow(t[i] - t[i - 1] - 25.0 / (generated + 1), 2);
        const double deviation = std::sqrt(squares / static_cast<double>(t.size() - 60));
        std::printf("      %ux a 40 fps: desviación %.2f ms\n", generated + 1, deviation);
        expect(b.record.count() == 60 && b.record.consumed == 60 && b.record.early == 0 && ordered && deviation < 1, "4x o más: completo, en orden y parejo");
    }
    // Extrapolando: el real sale antes que sus generados, y casi al llegar.
    for (unsigned generated : {1u, 3u, 5u}) {
        Bench b(true);
        b.generator->ms = 3;
        b.record.wanted = generated;
        b.record.ahead = true;
        b.pipeline->start();
        b.giveTurns(1000);
        const PreciseTimer timer;
        std::vector<double> given;
        const double start = nowMs() + 1;
        for (UINT64 seq = 1; seq <= 80; ++seq) {
            timer.waitUntil(start + static_cast<double>(seq) * 25, nullptr);
            given.push_back(nowMs());
            b.play(seq, seq, 0);
        }
        soon([&] { return b.record.consumed == 80 && b.record.generated.size() == std::size_t{79} * generated; });
        std::vector<std::pair<UINT64, unsigned>> right{{1, kRealImage}};
        for (UINT64 seq = 2; seq <= 80; ++seq)
            for (unsigned image = 0; image <= generated; ++image) right.push_back({seq, image});
        double squares = 0, latency = 0;
        const std::vector<double>& t = b.record.times;
        const std::size_t each = generated + 1, from = 1 + 39 * each;
        const bool complete = b.record.order == right && t.size() == right.size();
        for (std::size_t i = from; complete && i < t.size(); ++i) {
            squares += std::pow(t[i] - t[i - 1] - 25.0 / static_cast<double>(each), 2);
            if (right[i].second == kRealImage) latency = std::max(latency, t[i] - given[right[i].first - 1]);
        }
        const double deviation = std::sqrt(squares / static_cast<double>(t.size() - from));
        std::printf("      extrapolando en %ux a 40 fps: desviación %.2f ms, el real sale como mucho a los %.1f ms\n", generated + 1, deviation, latency);
        expect(complete && b.record.early == 0, "extrapolando sale primero el real y luego sus generados, sin faltar ninguno");
        expect(deviation < 1 && latency < 5, "a ritmo parejo y sin retener el real");
    }
    {
        // Cambiar de modo a media partida, y que la GPU no alcance: se descarta lo que todavía se está generando.
        Bench b(true, 20000);
        b.generator->ms = 4;
        b.record.wanted = 2;
        b.pipeline->start();
        b.giveTurns(20000);
        for (UINT64 n = 0; n < 6; ++n) {
            b.record.ahead = n % 2 == 1;
            b.play(1 + n * 30, 30 + n * 30, 25);
        }
        soon([&] { return b.record.consumed == 180; });
        std::printf("      cambiando de modo cada 30 frames: %zu reales de 180\n", b.record.count());
        // Al empezar a extrapolar sobra lo que se retenía: se pierde uno o dos por cada vez.
        expect(b.record.count() >= 174 && b.record.early == 0, "se puede cambiar de modo jugando");
        b.record.ahead = true;
        b.generator->ms = 11;
        b.play(181, 480, 9);
        const double end = nowMs();
        soon([&] { return b.record.consumed == 480; });
        std::printf("      extrapolando sin alcanzar: %zu reales de 300, termina %.0f ms después\n", b.record.count() - 180, nowMs() - end);
        expect(b.record.early == 0, "sin alcanzar, nunca se reescribe un frame que la GPU aún usa");
        expect(b.record.consumed == 480 && nowMs() - end < 300, "ni se pierden permisos ni se acumula atraso");
        for (UINT64 seq = 500; seq < 560; seq += 4) {
            b.play(seq, seq + 3, 9);
            b.pipeline->stop();
            b.pipeline->start();
        }
        soon([&] { return b.record.consumed == 540; });
        expect(b.record.early == 0 && b.record.consumed == 540, "ni al parar a media generación");
    }
    {
        Bench b(true);
        b.generator->ms = 2;
        b.pipeline->start();
        b.giveTurns(5000);
        b.test.toggle();
        b.play(1, 400, 12);
        const LimitTest::Status s = b.test.read();
        bool measured = !s.testing;
        for (unsigned n = 1; n <= kMaxGenerated; ++n) measured = measured && std::abs(s.ms[n - 1] - 2.0 * n) < 0.1;
        expect(measured, "la prueba de límite recorre todos los multiplicadores y termina");
        const std::size_t before = b.record.generated.size();
        b.play(401, 420, 12);
        soon([&] { return b.record.count() == 420; });
        expect(b.record.generated.size() - before <= 25, "y al acabar vuelve a lo elegido");
        b.test.toggle();
        b.test.toggle();
        expect(!b.test.read().testing, "se puede detener");
        b.transport->received = 4;
        b.generator->returned = 5;
        b.test.toggle(1);
        b.play(421, 520, 12);
        soon([&] { return !b.test.read().testing; });
        expect(std::abs(b.test.read().ms[0] - 9) < 0.1, "y si copiar tarda más que generar, cuenta eso");
    }
    {
        Bench b(true);
        b.pipeline->start();
        b.giveTurns(1000);
        b.generator->ms = 16;
        b.play(1, 60, 9);  // no alcanza: se pierden frames
        b.generator->ms = 12;
        b.play(61, 180, 1000.0 / 60);
        soon([&] { return !b.record.shown.empty() && b.record.shown.back() == 180; });
        const auto shown = std::count_if(b.record.shown.begin(), b.record.shown.end(), [](UINT64 seq) { return seq > 80; });
        std::printf("      tras un rato sin alcanzar: %td reales de los 100 siguientes\n", shown);
        expect(shown >= 99, "si vuelve a alcanzar, salen todos otra vez");
    }
    {
        Bench b(true);
        b.generator->ms = 30;
        b.pipeline->start();
        b.giveTurns(1000);
        b.play(1, 60, 1000.0 / 60);
        const double end = nowMs();
        soon([&] { return !b.record.shown.empty() && b.record.shown.back() == 60; });
        const double late = nowMs() - end;
        std::printf("      si generar tarda 30 ms: %zu reales de 60, el último sale %.0f ms después\n", b.record.count(), late);
        // Varía de 20 a 136 ms según en qué momento cae el último. Acumular atraso sería casi un segundo.
        expect(late < 200 && std::is_sorted(b.record.shown.begin(), b.record.shown.end()), "si la segunda GPU no alcanza, descarta y no acumula atraso");
        expect(soon([&] { return b.record.consumed == 60; }), "sin perder permisos");
    }
    std::printf("%s\n", failures ? "FALLÓ" : "todo bien");
    return failures ? 1 : 0;
}
