// Buffers iguales, uno por slot, en un heap que ven las dos GPUs. No decide quién los usa: eso es del transporte.
//
// Llevan imágenes más chicas que la textura de donde salen: leer solo una región de una textura compartida le
// cuesta de más a la RX 6600, y de un buffer no.
#pragma once

#include "adapters/d3d12/gpu_work.h"
#include "domain/frame_packet.h"

#include <vector>

// Dónde queda una imagen dentro de un buffer.
struct BufferImage {
    UINT64 offset = 0;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    ImageSize size;

    UINT rowPitch() const;
    UINT64 end() const;  // ahí puede empezar la siguiente
};

class SharedBuffers {
public:
    SharedBuffers(ID3D12Device* game, ID3D12Device* output, UINT64 bytes, std::size_t slots);

    UINT64 bytes() const { return bytes_; }  // de cada uno
    ID3D12Resource* onGame(std::size_t slot) const { return buffers_[slot].onGame.Get(); }
    ID3D12Resource* onOutput(std::size_t slot) const { return buffers_[slot].onOutput.Get(); }

private:
    struct Pair {
        ComPtr<ID3D12Resource> onGame, onOutput;
    };
    const UINT64 bytes_;
    ComPtr<ID3D12Heap> heapOnGame_, heapOnOutput_;
    std::vector<Pair> buffers_;
};

// Entre la esquina de una textura y el buffer.
void copyToBuffer(ID3D12GraphicsCommandList* list, ID3D12Resource* buffer, const BufferImage& at, ID3D12Resource* texture);
void copyFromBuffer(ID3D12GraphicsCommandList* list, ID3D12Resource* texture, ID3D12Resource* buffer, const BufferImage& at);
