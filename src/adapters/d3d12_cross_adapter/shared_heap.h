// Memoria del sistema que ven las dos GPUs. Quien la usa decide qué recursos pone encima y cuándo se tocan.
//
// La reserva el proceso y cada GPU la abre por su dirección. Así la copia no frena a la GPU del juego: hacia un heap
// compartido normal, la RTX 3080 trabaja a la mitad mientras dura (medido, docs/tareas/025). Si un driver no lo
// admite, se usa el heap normal.
#pragma once

#include "adapters/d3d12/gpu_work.h"

#include <memory>

class SharedHeap {
public:
    SharedHeap(ID3D12Device* game, ID3D12Device* output, UINT64 bytes, UINT64 alignment);

    ID3D12Heap* onGame() const { return onGame_.Get(); }
    ID3D12Heap* onOutput() const { return onOutput_.Get(); }

private:
    struct Free {
        void operator()(void* memory) const { VirtualFree(memory, 0, MEM_RELEASE); }
    };
    bool openByAddress(ID3D12Device* game, ID3D12Device* output, UINT64 bytes, UINT64 alignment);

    std::unique_ptr<void, Free> memory_;  // se suelta después de los heaps, que están encima
    ComPtr<ID3D12Heap> onGame_, onOutput_;
};

// Abre en la otra GPU un heap o un fence creado como compartido.
void openOnOther(ID3D12Device* owner, ID3D12DeviceChild* object, ID3D12Device* other, REFIID id, void** opened);
