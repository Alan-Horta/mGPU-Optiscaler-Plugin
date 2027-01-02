#pragma once

#include "adapters/d3d12/gpu_work.h"

#include <cstddef>

// Cuánto tarda cada copia en una cola de copia. Si la GPU no sabe medirlas, da 0.
// Cada lugar es del dueño de su frame: se lee cuando el frame ya terminó, y nunca se espera.
class CopyTimer {
public:
    CopyTimer(ID3D12Device* device, ID3D12CommandQueue* queue, std::size_t places);
    void begin(ID3D12GraphicsCommandList* list, std::size_t place) const;
    void end(ID3D12GraphicsCommandList* list, std::size_t place) const;
    double ms(std::size_t place) const;

private:
    ComPtr<ID3D12QueryHeap> stamps_;  // vacío si no se puede
    ComPtr<ID3D12Resource> read_;
    const UINT64* data_ = nullptr;
    UINT64 perSecond_ = 1;
};
