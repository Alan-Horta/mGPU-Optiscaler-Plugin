// El recorrido completo de los frames con una GPU y una pantalla falsas.
#include "application/frame_pipeline.h"

#if defined(__d3d12_h__) || defined(__dxgi_h__)
#error "el flujo no debe conocer D3D12 ni DXGI"
#endif

#include "common/errors.h"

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
    std::vector<UINT64> shown;
    UINT64 inBackbuffer = 0;
    int drains = 0;
    PresentMode mode;
    std::atomic<UINT64> heldUntil = 0;
    std::atomic<unsigned> consumed = 0;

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
    std::uint64_t sent() const override { return arrived_; }
    std::uint64_t released() const override { return released_; }
    void holdGameUntilSent(std::uint64_t seq) override { r_.heldUntil = seq; }
    std::uint64_t arrived() const override { return arrived_; }
    void notifyWhenArrived(std::uint64_t seq, HANDLE event) override {
        std::lock_guard lock(mutex_);
        if (arrived_ >= seq) SetEvent(event);
        else waiting_ = event, waitingFor_ = seq;
    }
    void receive(std::size_t slot, std::uint64_t releaseValue) override {
        std::lock_guard lock(r_.mutex);
        r_.inBackbuffer = frames_[slot];
        released_ = releaseValue;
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

class FakePresenter final : public Presenter {
public:
    explicit FakePresenter(Record& r) : r_(r) {}

    bool waitTurn(HANDLE stop) override {
        const HANDLE handles[] = {stop, turns_.get()};
        return WaitForMultipleObjects(2, handles, FALSE, INFINITE) != WAIT_OBJECT_0;
    }
    bool present(const PresentMode& mode) override {
        std::lock_guard lock(r_.mutex);
        r_.mode = mode;
        if (refuse) return false;
        check(answer, "Present falso");
        r_.shown.push_back(r_.inBackbuffer);
        return true;
    }
    void drain() override { ++r_.drains; }
    void giveTurns(LONG n) { ReleaseSemaphore(turns_.get(), n, nullptr); }

    std::atomic<bool> refuse = false;
    std::atomic<HRESULT> answer = S_OK;

private:
    Record& r_;
    const Handle turns_{CreateSemaphoreW(nullptr, 0, 1000, nullptr)};
};

struct Bench {
    explicit Bench(bool instant) : presenter(record) {
        auto t = std::make_unique<FakeTransport>(record, instant);
        transport = t.get();
        pipeline = std::make_unique<FramePipeline>(std::move(t), presenter, [this](unsigned n) { record.consumed += n; });
    }
    Record record;
    FakePresenter presenter;
    FakeTransport* transport;
    std::unique_ptr<FramePipeline> pipeline;
};

}  // namespace

int main() {
    {
        Bench b(true);
        b.pipeline->start();
        b.presenter.giveTurns(100);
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
        b.presenter.giveTurns(1);
        expect(soon([&] { return b.record.consumed == 3; }) && b.record.shown == std::vector<UINT64>{3}, "pantalla lenta: sale el más nuevo y los viejos se pierden");
    }
    {
        Bench b(false);
        b.pipeline->start();
        b.presenter.giveTurns(10);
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
        b.presenter.giveTurns(1);
        expect(soon([&] { return b.record.count() == 1; }), "y al seguir sale");
        b.pipeline->submit({0, {}}, 2, {});
        b.pipeline.reset();
        expect(b.record.consumed == 2, "al destruirse devuelve lo que no salió");
        expect(b.record.drains == 2, "y espera a las dos GPUs aunque una falle");
    }
    {
        Bench b(true);
        b.pipeline->start();
        b.presenter.refuse = true;
        b.presenter.giveTurns(1);
        b.pipeline->submit({0, {}}, 1, {});
        expect(soon([&] { return b.record.consumed == 1; }) && b.pipeline->failure() == S_OK, "un Present negado por cambio de pantalla no lo detiene");
        b.presenter.refuse = false;
        b.presenter.giveTurns(1);
        b.pipeline->submit({0, {}}, 2, {});
        expect(soon([&] { return b.record.count() == 1; }), "y el siguiente sale");
        b.presenter.answer = E_ABORT;
        b.presenter.giveTurns(1);
        b.pipeline->submit({0, {}}, 3, {});
        expect(soon([&] { return b.record.consumed == 2 + FramePipeline::kSlots; }) && b.pipeline->failure() == E_ABORT,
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
            b.presenter.giveTurns(1);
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
    std::printf("%s\n", failures ? "FALLÓ" : "todo bien");
    return failures ? 1 : 0;
}
