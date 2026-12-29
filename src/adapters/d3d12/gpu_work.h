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

D3D12_RESOURCE_BARRIER transition(ID3D12Resource* r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to);
// Copia la primera imagen de una textura a la esquina de otra; box vacío es entera.
void copyRegion(ID3D12GraphicsCommandList* list, ID3D12Resource* to, ID3D12Resource* from, const D3D12_BOX* box);
ComPtr<ID3D12Resource> createTexture(ID3D12Device* device, DXGI_FORMAT format, UINT width, UINT height, D3D12_RESOURCE_STATES state,
                                     D3D12_RESOURCE_FLAGS flags = D3D12_RESOURCE_FLAG_NONE);

struct Commands {
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;

    void create(ID3D12Device* device, D3D12_COMMAND_LIST_TYPE type);
    void begin();
    void submit(ID3D12CommandQueue* queue);
};
