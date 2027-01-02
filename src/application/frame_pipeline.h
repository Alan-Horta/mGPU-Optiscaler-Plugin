// Recorrido de un frame: imágenes del juego -> transporte -> generador -> pantalla. No conoce D3D12 ni DXGI.
// Vive mientras no cambien el tamaño ni el formato; para eso se destruye y se hace otro.
//
//   hilo del juego:     submit(), sin esperar a la GPU que presenta.
//   hilo que genera:    toma el frame más nuevo que llegó, lo recibe y manda generar.
//   hilo que presenta:  toma el más nuevo ya preparado y muestra los generados y el real, cada uno a su hora.
//                       Extrapolando, el real sale primero, mientras sus generados aún se hacen.
//
// Entre un hilo y el siguiente hay un LatestFrameRing: si el de adelante no alcanza, se pierden frames viejos.
#pragma once

#include "application/pipeline_stats.h"
#include "common/clock.h"
#include "common/handle.h"
#include "domain/latest_frame_ring.h"
#include "domain/output_governor.h"
#include "domain/pacing_policy.h"
#include "ports/generator.h"
#include "ports/presenter.h"
#include "ports/transport.h"

#include <atomic>
#include <functional>
#include <memory>
#include <thread>

struct PipelineParts {
    std::unique_ptr<Transport> transport;
    std::unique_ptr<Generator> generator;
    std::unique_ptr<Presenter> presenter;
    std::function<Generation()> wanted;  // qué generar por frame real; vacío es 2x. Lo llama el hilo que genera
    std::function<void(unsigned generated, double workMs, double copiesMs)> onGenerated;  // opcional: lo que tardó un frame en generarse y en cruzar; el mismo hilo
    SummaryListener everySecond;  // opcional; se llama desde el hilo que presenta
};

class FramePipeline {
public:
    static constexpr std::size_t kSlots = 3;   // los que cruzan
    static constexpr std::size_t kFrames = 3;  // los que ya llegaron: uno generándose, uno esperando y uno en pantalla

    // onConsumed(n): n frames del juego dejaron de estar pendientes, mostrados o no.
    FramePipeline(PipelineParts parts, std::function<void(unsigned)> onConsumed);
    ~FramePipeline();
    FramePipeline(const FramePipeline&) = delete;
    FramePipeline& operator=(const FramePipeline&) = delete;

    // Repetirlas no hace nada. stop() conserva los frames pendientes, menos el que se esté mostrando.
    void start();
    void stop();

    // false si se descartó porque las GPUs tienen ocupados todos los slots. Si lo acepta, sus
    // imágenes no se pueden reescribir hasta que salga: ver holdGameUntilSent().
    bool submit(const FramePacket& packet, UINT64 seq, const PresentMode& mode);
    // Detiene al juego hasta que toque mostrar su frame; si se está generando, hasta que toque el anterior.
    void waitTaken(UINT64 seq, DWORD timeoutMs);
    void holdGameUntilSent(UINT64 seq) { parts_.transport->holdGameUntilSent(seq); }
    // Mínimo entre frames del juego para que la salida los pueda mostrar todos; 0 si no hace falta.
    double gameInterval() const { return gameInterval_; }
    // Error que detuvo los hilos, o S_OK.
    HRESULT failure() const { return failure_; }

private:
    struct Sent {
        PresentMode mode;
        double submittedAt = 0;
        std::optional<FrameInputs> inputs;
    };
    struct Prepared {
        PresentMode mode;
        double submittedAt = 0;
        UINT64 seq = 0;
        Generation generation;
    };
    // Lo que falta por apuntar en readyAt_. Solo el hilo que genera.
    struct Generating {
        UINT64 value = 0;
        unsigned next = kRealImage, last = 0;
    };
    // Permisos que faltan por devolver al juego. Al generar se devuelven antes: ver prepare().
    static unsigned owed(const Prepared& p) { return p.generation.count ? 0 : 1; }
    using SentRing = LatestFrameRing<Sent, kSlots>;
    using PreparedRing = LatestFrameRing<Prepared, kFrames>;

    void run(const wchar_t* name, void (FramePipeline::*body)());
    void generateAll();
    bool waitArrived();
    std::optional<std::size_t> waitFreeFrame();
    void stampReady();
    void prepare(const SentRing::Taken& taken, std::size_t frame);
    void presentAll();
    struct ToShow {
        PreparedRing::Taken taken;
        unsigned owed = 0;  // de los que se perdieron por mostrar este
    };
    std::optional<ToShow> waitPrepared();
    void show(const ToShow& next);
    bool showPaced(const PreparedRing::Taken& taken);
    bool showReal(const PreparedRing::Taken& taken);
    // Los del Presenter, contando lo que la salida hace esperar.
    bool waitTurn();
    bool present(const PreparedRing::Taken& taken, unsigned image);
    void govern(const Prepared& frame, bool complete);
    bool waitImage(UINT64 value, unsigned image);
    void waitFinished(UINT64 value);
    void observeReady(std::size_t frame, const Prepared& prepared);
    void countDropped(unsigned frames);
    void fail(const std::exception& e);

    const PipelineParts parts_;
    const std::function<void(unsigned)> onConsumed_;
    SentRing sent_;
    PreparedRing prepared_;
    PipelineStats stats_;
    PacingPolicy pacing_;  // solo el hilo que presenta, como los cinco siguientes
    OutputGovernor governor_;
    UINT governedSync_ = 0;
    double blocked_ = 0, late_ = 0, step_ = 0;  // del frame que se muestra
    std::atomic<double> gameInterval_ = 0;
    const PreciseTimer timer_;
    const Handle stop_ = makeEvent(true), published_ = makeEvent(false), arrived_ = makeEvent(false), taken_ = makeEvent(false);
    const Handle readyToShow_ = makeEvent(false), readyToStamp_ = makeEvent(false), imageReady_ = makeEvent(false);
    std::atomic<UINT64> lastTaken_ = 0;
    std::atomic<bool> generatingNow_ = false, aheadNow_ = false;
    std::atomic<HRESULT> failure_ = S_OK;
    std::atomic<double> readyAt_[kFrames][1 + kMaxGenerated] = {};  // cuándo se pudo mostrar cada imagen; 0 si aún no se sabe
    Generating generating_[kFrames] = {};
    UINT64 preparations_ = 0, lastWithInputs_ = 0;  // solo el hilo que genera
    UINT64 releases_ = 0;                           // solo el hilo que presenta, como los dos siguientes
    double after_[1 + kMaxGenerated] = {};          // cuánto después de la primera está lista cada imagen, en orden de salida
    Generation afterOf_;                            // con qué se midió
    std::thread generates_, presents_;
};
