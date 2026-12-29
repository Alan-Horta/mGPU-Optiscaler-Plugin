// Recorrido de un frame: imagen del juego -> heap compartido -> backbuffer de la otra GPU.
// Vive mientras no cambien el tamaño ni el formato; para eso se destruye y se hace otro.
//
//   hilo del juego: submit(), sin esperar a la GPU que presenta.
//   hilo propio:    espera turno de pantalla, toma el frame más nuevo, lo copia y presenta.
#pragma once

#include "../adapters/d3d12_cross_adapter/color_transport.h"
#include "../adapters/dxgi/second_gpu_output.h"
#include "../domain/latest_frame_ring.h"

#include <atomic>
#include <functional>
#include <thread>

class FramePipeline {
public:
    // onConsumed(n): n frames del juego dejaron de estar pendientes, mostrados o no.
    FramePipeline(ID3D12Device* game, SecondGpuOutput& output, UINT64 width, UINT height, DXGI_FORMAT format,
                  std::function<void(unsigned)> onConsumed);
    ~FramePipeline();
    FramePipeline(const FramePipeline&) = delete;
    FramePipeline& operator=(const FramePipeline&) = delete;

    // Repetirlas no hace nada. stop() conserva los frames pendientes.
    void start();
    void stop();

    // false si se descartó porque las GPUs tienen ocupados todos los slots. Si lo acepta, image
    // no se puede reescribir hasta que copied() llegue a seq.
    bool submit(ID3D12Resource* image, ID3D12Fence* drawn, UINT64 seq, UINT sync, UINT flags);
    void waitTaken(UINT64 seq, DWORD timeoutMs);
    ID3D12Fence* copied() const { return transport_.readyOnGame(); }
    // Error que detuvo el hilo, o S_OK.
    HRESULT failure() const { return failure_; }

private:
    struct Frame {
        UINT sync = 0;
        UINT flags = 0;
        INT64 submittedAt = 0;
    };
    struct Stats {
        INT64 since = 0, lastPresent = 0, latencySum = 0, latencyMax = 0, gapMax = 0;
        unsigned shown = 0, failed = 0;
    };
    void run();
    void report(const Frame& frame, HRESULT result);

    SecondGpuOutput& output_;
    ColorTransport transport_;
    LatestFrameRing<Frame, ColorTransport::kSlots> ring_;
    std::function<void(unsigned)> onConsumed_;
    const Handle stop_ = makeEvent(true), published_ = makeEvent(false), progress_ = makeEvent(false), taken_ = makeEvent(false);
    std::atomic<UINT64> lastTaken_ = 0;
    std::atomic<HRESULT> failure_ = S_OK;
    std::atomic<unsigned> submitted_ = 0, skipped_ = 0, dropped_ = 0;
    UINT64 releases_ = 0;  // solo el hilo propio
    Stats stats_;          // solo el hilo propio
    std::thread thread_;
};
