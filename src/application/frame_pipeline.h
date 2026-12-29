// Recorrido de un frame: imágenes del juego -> transporte -> pantalla. No conoce D3D12 ni DXGI.
// Vive mientras no cambien el tamaño ni el formato; para eso se destruye y se hace otro.
//
//   hilo del juego: submit(), sin esperar a la GPU que presenta.
//   hilo propio:    espera turno de pantalla, toma el frame más nuevo, lo recibe y lo presenta.
#pragma once

#include "application/pipeline_stats.h"
#include "common/handle.h"
#include "domain/latest_frame_ring.h"
#include "ports/presenter.h"
#include "ports/transport.h"

#include <atomic>
#include <functional>
#include <memory>
#include <thread>

class FramePipeline {
public:
    static constexpr std::size_t kSlots = 3;

    // Es dueño del transporte, que debe tener kSlots. presenter tiene que vivir más que él.
    // onConsumed(n): n frames del juego dejaron de estar pendientes, mostrados o no.
    FramePipeline(std::unique_ptr<Transport> transport, Presenter& presenter, std::function<void(unsigned)> onConsumed);
    ~FramePipeline();
    FramePipeline(const FramePipeline&) = delete;
    FramePipeline& operator=(const FramePipeline&) = delete;

    // Repetirlas no hace nada. stop() conserva los frames pendientes.
    void start();
    void stop();

    // false si se descartó porque las GPUs tienen ocupados todos los slots. Si lo acepta, sus
    // imágenes no se pueden reescribir hasta que salga: ver holdGameUntilSent().
    bool submit(const FramePacket& packet, UINT64 seq, const PresentMode& mode);
    void waitTaken(UINT64 seq, DWORD timeoutMs);
    void holdGameUntilSent(UINT64 seq) { transport_->holdGameUntilSent(seq); }
    // Error que detuvo el hilo, o S_OK.
    HRESULT failure() const { return failure_; }

private:
    struct Frame {
        PresentMode mode;
        INT64 submittedAt = 0;
    };
    using Ring = LatestFrameRing<Frame, kSlots>;
    void run();
    std::optional<Ring::Taken> waitFrame();
    void show(const Ring::Taken& taken);
    void fail(const std::exception& e);

    const std::unique_ptr<Transport> transport_;
    Presenter& presenter_;
    const std::function<void(unsigned)> onConsumed_;
    Ring ring_;
    PipelineStats stats_;
    const Handle stop_ = makeEvent(true), published_ = makeEvent(false), arrived_ = makeEvent(false), taken_ = makeEvent(false);
    std::atomic<UINT64> lastTaken_ = 0;
    std::atomic<HRESULT> failure_ = S_OK;
    UINT64 releases_ = 0;  // solo el hilo propio
    std::thread thread_;
};
