// Texturas iguales, una por slot, en un heap que ven las dos GPUs. No decide quién las usa: eso
// es del transporte.
#pragma once

#include "adapters/d3d12/gpu_work.h"

#include <vector>

class SharedTextures {
public:
    SharedTextures(ID3D12Device* game, ID3D12Device* output, DXGI_FORMAT format, UINT64 width, UINT height, std::size_t slots);

    ID3D12Resource* onGame(std::size_t slot) const { return textures_[slot].onGame.Get(); }
    ID3D12Resource* onOutput(std::size_t slot) const { return textures_[slot].onOutput.Get(); }

private:
    struct Pair {
        ComPtr<ID3D12Resource> onGame, onOutput;
    };
    ComPtr<ID3D12Heap> heapOnGame_, heapOnOutput_;
    std::vector<Pair> textures_;
};

// Abre en la otra GPU un heap o un fence creado como compartido.
void openOnOther(ID3D12Device* owner, ID3D12DeviceChild* object, ID3D12Device* other, REFIID id, void** opened);
