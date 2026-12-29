// Lleva cada frame de la GPU del juego a la que presenta, por texturas compartidas: el color y, si
// el juego los dio, la profundidad y los vectores.
//
// Cada slot tiene sus texturas y una lista de comandos por lado. Su dueño lo decide LatestFrameRing
// con dos fences:
//   ready      lo señala la cola de copia de la GPU del juego, con el número de frame.
//   received   de OutputFrames; lo señala la cola de copia de la otra GPU, al terminar de leer las texturas.
// Las listas y lo anotado en el slot son de su dueño: no se tocan mientras una GPU las usa.
#pragma once

#include "adapters/d3d12/game_inputs.h"
#include "adapters/d3d12/game_queue.h"
#include "adapters/d3d12/output_frames.h"
#include "adapters/d3d12_cross_adapter/shared_textures.h"
#include "ports/transport.h"

#include <memory>
#include <vector>

class FrameTransport final : public Transport {
public:
    // Los buffers del juego son iguales entre sí. Ellos, game e inputs tienen que vivir más que el transporte.
    FrameTransport(GameQueue& game, std::shared_ptr<OutputFrames> frames, std::vector<ID3D12Resource*> buffers, const GameInputs& inputs,
                   std::size_t slots);

    // Las imágenes del paquete están en COMMON y no cambian hasta que sent() llega a seq; la copia no
    // empieza antes de que el juego termine de dibujarlas.
    bool send(std::size_t slot, const FramePacket& packet, std::uint64_t seq) override;
    std::uint64_t sent() const override { return completed(readyOnGame_.Get()); }
    std::uint64_t released() const override { return completed(frames_->received()); }
    void holdGameUntilSent(std::uint64_t seq) override { game_.waitFor(readyOnGame_.Get(), seq); }

    std::uint64_t arrived() const override { return completed(readyOnOutput_.Get()); }
    void notifyWhenArrived(std::uint64_t seq, HANDLE event) override { HR(readyOnOutput_->SetEventOnCompletion(seq, event)); }
    bool receive(std::size_t slot, std::size_t frame, std::uint64_t value) override;

    void drain() override;

private:
    struct Slot {
        Commands send, receive;
        std::optional<FrameInputs> inputs;
    };
    struct SharedInputs {
        SharedTextures depth, motion;
    };
    bool prepareInputs();

    GameQueue& game_;
    const std::shared_ptr<OutputFrames> frames_;
    const std::vector<ID3D12Resource*> buffers_;
    const GameInputs& inputs_;
    const SharedTextures color_;
    // Los crea el hilo del juego antes de publicar el primer slot que los usa; después no cambian.
    std::unique_ptr<const SharedInputs> shared_;
    bool inputsFailed_ = false;
    ComPtr<ID3D12CommandQueue> sendQueue_, receiveQueue_;
    std::vector<Slot> slots_;
    ComPtr<ID3D12Fence> readyOnGame_, readyOnOutput_;
};
