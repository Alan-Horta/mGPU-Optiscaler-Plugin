// Lleva cada frame de la GPU del juego a la que presenta, por texturas compartidas: el color y, si
// el juego los dio, la profundidad y los vectores.
//
// Cada slot tiene sus texturas y una lista de comandos por lado. Su dueño lo decide LatestFrameRing
// con dos fences:
//   ready      lo señala la cola de copia de la GPU del juego, con el número de frame.
//   released   lo señala la cola que presenta, al terminar de leer las texturas.
// Las listas y lo anotado en el slot son de su dueño: no se tocan mientras una GPU las usa.
//
// depth() y motion() son una copia en la GPU que presenta, del último frame recibido con datos.
// Solo las usa su cola, así que el orden de envío basta para protegerlas.
#pragma once

#include "adapters/d3d12/game_inputs.h"
#include "adapters/d3d12/game_queue.h"
#include "adapters/d3d12_cross_adapter/shared_textures.h"
#include "adapters/dxgi/second_gpu_output.h"
#include "ports/transport.h"

#include <memory>
#include <vector>

class FrameTransport final : public Transport {
public:
    // Los buffers del juego son iguales entre sí. Todo lo que recibe tiene que vivir más que el transporte.
    FrameTransport(GameQueue& game, SecondGpuOutput& output, std::vector<ID3D12Resource*> buffers, const GameInputs& inputs, std::size_t slots);

    // Las imágenes del paquete están en COMMON y no cambian hasta que sent() llega a seq; la copia no
    // empieza antes de que el juego termine de dibujarlas.
    bool send(std::size_t slot, const FramePacket& packet, std::uint64_t seq) override;
    std::uint64_t sent() const override { return completed(readyOnGame_.Get()); }
    std::uint64_t released() const override { return completed(released_.Get()); }
    void holdGameUntilSent(std::uint64_t seq) override { game_.waitFor(readyOnGame_.Get(), seq); }

    std::uint64_t arrived() const override { return completed(readyOnOutput_.Get()); }
    void notifyWhenArrived(std::uint64_t seq, HANDLE event) override { HR(readyOnOutput_->SetEventOnCompletion(seq, event)); }
    // El backbuffer entra y sale en PRESENT.
    void receive(std::size_t slot, std::uint64_t releaseValue) override;

    void drain() override { drainQueue(game_.device(), copyQueue_.Get(), "copia de la GPU del juego"); }

    // En COPY_DEST. Vacías hasta que llega el primer frame con datos.
    ID3D12Resource* depth() const { return shared_ ? shared_->depthOnOutput.Get() : nullptr; }
    ID3D12Resource* motion() const { return shared_ ? shared_->motionOnOutput.Get() : nullptr; }

private:
    struct Slot {
        Commands send, receive;
        std::optional<FrameInputs> inputs;
    };
    struct SharedInputs {
        SharedTextures depth, motion;
        ComPtr<ID3D12Resource> depthOnOutput, motionOnOutput;
    };
    bool prepareInputs();

    GameQueue& game_;
    SecondGpuOutput& output_;
    const std::vector<ID3D12Resource*> buffers_;
    const GameInputs& inputs_;
    const SharedTextures color_;
    // Los crea el hilo del juego antes de publicar el primer slot que los usa; después no cambian.
    std::unique_ptr<const SharedInputs> shared_;
    bool inputsFailed_ = false;
    ComPtr<ID3D12CommandQueue> copyQueue_;
    std::vector<Slot> slots_;
    ComPtr<ID3D12Fence> readyOnGame_, readyOnOutput_, released_;
};
