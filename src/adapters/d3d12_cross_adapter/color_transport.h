// Lleva el color de la GPU del juego a la que presenta, por un heap compartido.
//
// Cada slot tiene una textura row-major vista desde las dos GPUs y una lista de comandos por
// lado. El dueño del slot lo decide LatestFrameRing con dos fences:
//   ready      lo señala la cola de copia de la GPU del juego, con el número de frame.
//   released   lo señala la cola que presenta, al terminar de leer la textura.
// Las listas del slot son de su dueño: no se graban mientras una GPU las ejecuta.
#pragma once

#include "adapters/d3d12/game_queue.h"
#include "adapters/d3d12/gpu_work.h"
#include "adapters/dxgi/second_gpu_output.h"
#include "ports/transport.h"

#include <vector>

class ColorTransport final : public Transport {
public:
    // Los buffers del juego son iguales entre sí. Ellos, game y output tienen que vivir más que el transporte.
    ColorTransport(GameQueue& game, SecondGpuOutput& output, std::vector<ID3D12Resource*> buffers, std::size_t slots);

    // El buffer está en COMMON y no cambia hasta que sent() llega a seq; la copia no empieza antes
    // de que el juego termine de dibujarlo.
    void send(std::size_t slot, std::size_t buffer, std::uint64_t seq) override;
    std::uint64_t sent() const override { return completed(readyOnGame_.Get()); }
    std::uint64_t released() const override { return completed(released_.Get()); }
    void holdGameUntilSent(std::uint64_t seq) override { game_.waitFor(readyOnGame_.Get(), seq); }

    std::uint64_t arrived() const override { return completed(readyOnOutput_.Get()); }
    void notifyWhenArrived(std::uint64_t seq, HANDLE event) override { HR(readyOnOutput_->SetEventOnCompletion(seq, event)); }
    // El backbuffer entra y sale en PRESENT.
    void receive(std::size_t slot, std::uint64_t releaseValue) override;

    void drain() override { drainQueue(game_.device(), copyQueue_.Get(), "copia de la GPU del juego"); }

private:
    struct Slot {
        ComPtr<ID3D12Resource> onGame, onOutput;
        Commands send, receive;
    };
    GameQueue& game_;
    SecondGpuOutput& output_;
    const std::vector<ID3D12Resource*> buffers_;
    ComPtr<ID3D12CommandQueue> copyQueue_;
    ComPtr<ID3D12Heap> heapOnGame_, heapOnOutput_;
    std::vector<Slot> slots_;
    ComPtr<ID3D12Fence> readyOnGame_, readyOnOutput_, released_;
};
