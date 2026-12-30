// Texturas iguales, una por slot, en un heap que ven las dos GPUs. No decide quién las usa: eso
// es del transporte.
#pragma once

#include "adapters/d3d12_cross_adapter/shared_heap.h"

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
    std::unique_ptr<const SharedHeap> heap_;
    std::vector<Pair> textures_;
};
