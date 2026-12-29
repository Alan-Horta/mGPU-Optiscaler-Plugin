// La cola de la GPU del juego y el fence que dice hasta qué frame terminó de dibujar.
#pragma once

#include "adapters/d3d12/gpu_work.h"
#include "common/handle.h"

class GameQueue {
public:
    explicit GameQueue(ID3D12CommandQueue* queue);

    ID3D12Device* device() const { return device_.Get(); }
    // Llega a seq cuando la GPU termina ese frame.
    ID3D12Fence* drawn() const { return drawn_.Get(); }

    void markDrawn(UINT64 seq) { HR(queue_->Signal(drawn_.Get(), seq)); }
    // Detiene al hilo, un segundo como mucho.
    void waitDrawn(UINT64 seq);
    // Espera a que termine todo lo enviado. Lanza si no termina en 5 s.
    void drain() { drainQueue(device_.Get(), queue_.Get(), "GPU del juego"); }
    // Detiene a la GPU, no al hilo.
    void waitFor(ID3D12Fence* fence, UINT64 value) { HR(queue_->Wait(fence, value)); }

private:
    const ComPtr<ID3D12CommandQueue> queue_;
    ComPtr<ID3D12Device> device_;
    ComPtr<ID3D12Fence> drawn_;
    const Handle drawnEvent_ = makeEvent(false);
};
