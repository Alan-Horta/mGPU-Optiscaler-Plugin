// Hace que una cola no se anuncie como directa.
// Los overlays que se enganchan con el juego ya abierto (el de Rockstar, por ejemplo) toman por cola del juego la
// primera directa que ven trabajar. Si es la de la segunda GPU, le mandan trabajo hecho en la del juego: el driver
// revienta, o el overlay no arranca nunca y el juego se queda cargando.
#pragma once

#include <windows.h>

#include <d3d12.h>
#include <wrl/client.h>

#include <vector>

using Microsoft::WRL::ComPtr;

// Solo cambia lo que contesta GetDesc() de esa cola; las demás del proceso quedan igual. Al destruirse la deja como estaba.
// Construir y destruir sin nadie más usando la cola.
class DiscreetQueue {
public:
    explicit DiscreetQueue(ComPtr<ID3D12CommandQueue> queue);
    ~DiscreetQueue();
    DiscreetQueue(const DiscreetQueue&) = delete;
    DiscreetQueue& operator=(const DiscreetQueue&) = delete;

private:
    const ComPtr<ID3D12CommandQueue> queue_;
    void** const original_;     // tabla de funciones de D3D12, la que comparten todas las colas
    std::vector<void*> table_;  // copia con otro GetDesc, precedida por la información de tipo
};
