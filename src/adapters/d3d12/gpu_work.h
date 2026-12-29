// Fences, esperas y listas de comandos que comparten los adaptadores.
#pragma once

#include "common/errors.h"

#include <windows.h>

#include <d3d12.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

// Valor alcanzado por el fence. Si el dispositivo se perdió, lanza: UINT64_MAX no es trabajo terminado.
UINT64 completed(ID3D12Fence* fence);

// Espera a que termine todo lo enviado a la cola. Lanza si no termina en 5 s.
void drainQueue(ID3D12Device* device, ID3D12CommandQueue* queue, const char* name);

struct Commands {
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;

    void create(ID3D12Device* device, D3D12_COMMAND_LIST_TYPE type);
    void begin();
    void submit(ID3D12CommandQueue* queue);
};
