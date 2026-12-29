// Lleva el color de la GPU del juego a la que presenta, por un heap compartido.
//
// Cada slot tiene una textura row-major vista desde las dos GPUs y una lista de comandos por
// lado. El dueño del slot lo decide LatestFrameRing con dos fences:
//   ready()    lo señala la cola de copia de la GPU del juego, con el número de frame.
//   released() lo señala la cola que presenta, al terminar de leer la textura.
// Las listas del slot son de su dueño: no se graban mientras una GPU las ejecuta.
#pragma once

#include "../support.h"

#include <array>

class ColorTransport {
public:
    static constexpr UINT kSlots = 3;

    ColorTransport(ID3D12Device* game, ID3D12Device* output, UINT64 width, UINT height, DXGI_FORMAT format);

    // Hilo del juego, con el slot en Filling. image está en COMMON y no cambia hasta que ready()
    // llega a seq; la copia no empieza antes de que drawn llegue a seq.
    void send(UINT slot, ID3D12Resource* image, ID3D12Fence* drawn, UINT64 seq);
    // Hilo que presenta, con el slot en Reading. target entra y sale en PRESENT.
    void receive(UINT slot, ID3D12CommandQueue* queue, ID3D12Resource* target, UINT64 releaseValue);

    ID3D12Fence* readyOnGame() const { return readyOnGame_.Get(); }
    ID3D12Fence* readyOnOutput() const { return readyOnOutput_.Get(); }
    ID3D12Fence* released() const { return released_.Get(); }
    void drainCopies() { drain(game_.Get(), copyQueue_.Get(), "copia de la GPU del juego"); }

private:
    ComPtr<ID3D12Device> game_, output_;
    ComPtr<ID3D12CommandQueue> copyQueue_;
    ComPtr<ID3D12Heap> heapOnGame_, heapOnOutput_;
    std::array<ComPtr<ID3D12Resource>, kSlots> onGame_, onOutput_;
    std::array<Commands, kSlots> sendCommands_, receiveCommands_;
    ComPtr<ID3D12Fence> readyOnGame_, readyOnOutput_, released_;
};
