// Los buffers donde dibuja el juego, en su GPU, y cuál le toca.
//
// Un buffer es del juego hasta su Present; desde ahí, de la copia, hasta que el transporte saca el
// frame busyUntil. La cola del juego espera a eso antes de volver a escribirlo.
#pragma once

#include "adapters/d3d12/gpu_work.h"

#include <dxgi1_6.h>

#include <atomic>
#include <vector>

class GameBuffers {
public:
    void create(ID3D12Device* device, const DXGI_SWAP_CHAIN_DESC1& desc);
    void clear() { buffers_.clear(); }

    ID3D12Resource* image(std::size_t i) const { return i < buffers_.size() ? buffers_[i].image.Get() : nullptr; }
    std::vector<ID3D12Resource*> images() const;

    // El que dibuja el juego ahora. Se puede leer desde cualquier hilo.
    UINT current() const { return index_; }
    void markSent(UINT64 seq) { buffers_[index_].busyUntil = seq; }
    // Frame que tiene que salir antes de reusar el siguiente; 0 si está libre.
    UINT64 nextBusyUntil() const { return buffers_[next()].busyUntil; }
    void advance() { index_ = next(); }

private:
    struct Buffer {
        ComPtr<ID3D12Resource> image;
        UINT64 busyUntil = 0;
    };
    UINT next() const { return (index_ + 1) % static_cast<UINT>(buffers_.size()); }

    std::vector<Buffer> buffers_;
    std::atomic<UINT> index_ = 0;
};
