// La cola con la que el juego dibuja y el fence que dice hasta qué frame terminó. Cómo se espera y se señala en ella
// depende de la API del juego; el fence siempre es de D3D12, porque de ahí en adelante todo lo es.
#pragma once

#include "adapters/d3d12/gpu_work.h"
#include "common/handle.h"

class GameQueue {
public:
    virtual ~GameQueue() = default;

    ID3D12Device* device() const { return device_.Get(); }
    // Llega a seq cuando la GPU termina ese frame.
    ID3D12Fence* drawn() const { return drawn_.Get(); }
    // Detiene al hilo, un segundo como mucho.
    void waitDrawn(UINT64 seq);

    virtual void markDrawn(UINT64 seq) = 0;
    // Espera a que termine todo lo enviado. Lanza si no termina en 5 s.
    virtual void drain() = 0;
    // Detiene a la GPU, no al hilo.
    virtual void waitFor(ID3D12Fence* fence, UINT64 value) = 0;

protected:
    GameQueue(ComPtr<ID3D12Device> device, D3D12_FENCE_FLAGS drawnFlags);

private:
    const ComPtr<ID3D12Device> device_;
    ComPtr<ID3D12Fence> drawn_;
    const Handle drawnEvent_ = makeEvent(false);
};

class D3D12GameQueue final : public GameQueue {
public:
    explicit D3D12GameQueue(ID3D12CommandQueue* queue);

    void markDrawn(UINT64 seq) override { HR(queue_->Signal(drawn(), seq)); }
    void drain() override { drainQueue(device(), queue_.Get(), "GPU del juego"); }
    void waitFor(ID3D12Fence* fence, UINT64 value) override { HR(queue_->Wait(fence, value)); }

private:
    const ComPtr<ID3D12CommandQueue> queue_;
};
