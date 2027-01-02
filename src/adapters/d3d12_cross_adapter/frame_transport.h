// Lleva cada frame de la GPU del juego a la que presenta, por memoria que ven las dos: el color en una textura y,
// si el juego los dio, la profundidad y los vectores en un buffer. La imagen sin interfaz, solo si se pide, en otra textura.
//
// Cada slot tiene su textura, su buffer y una lista de comandos por lado. Su dueño lo decide LatestFrameRing
// con dos fences:
//   ready      lo señala la cola de copia de la GPU del juego: kParts valores por frame, uno por parte. Con imagen sin
//              interfaz se salta el suyo: el del color, que es mayor, llega cuando ya salieron las dos.
//   received   de OutputFrames; lo señala la cola de copia de la otra GPU, al terminar de leer el slot.
// Un frame cruza en cuatro partes: profundidad, vectores, imagen sin interfaz y color. Cada una sale mientras la segunda GPU lee la anterior,
// menos las dos últimas, que salen juntas (ver send).
// Se puede recibir desde la primera: la cola que lee espera en la GPU a cada parte antes de tocarla. Pero el
// slot no se reescribe hasta que salió la última: sent() solo cuenta frames completos.
//
// Si presenta la GPU del juego, ella también lee el color del slot, para mostrar el real sin que pase por la otra. El
// slot se libera cuando lo leyeron las dos.
// Las listas y lo anotado en el slot son de su dueño: no se tocan mientras una GPU las usa.
#pragma once

#include "adapters/d3d12/game_inputs.h"
#include "adapters/d3d12/game_queue.h"
#include "adapters/d3d12/output_frames.h"
#include "adapters/d3d12_cross_adapter/copy_timer.h"
#include "adapters/d3d12_cross_adapter/shared_buffers.h"
#include "adapters/d3d12_cross_adapter/shared_textures.h"
#include "ports/transport.h"

#include <algorithm>
#include <array>
#include <memory>
#include <vector>

class FrameTransport final : public Transport {
public:
    // Los buffers del juego son iguales entre sí. Ellos, game e inputs tienen que vivir más que el transporte.
    // back: los frames en la GPU del juego, si es ella la que presenta; el transporte deja ahí el real.
    FrameTransport(GameQueue& game, std::shared_ptr<OutputFrames> frames, std::vector<ID3D12Resource*> buffers, const GameInputs& inputs,
                   std::size_t slots, std::shared_ptr<OutputFrames> back = nullptr);

    // Las imágenes del paquete están en COMMON y no cambian hasta que sent() llega a seq; la copia no
    // empieza antes de que el juego termine de dibujarlas.
    bool send(std::size_t slot, const FramePacket& packet, std::uint64_t seq) override;
    std::uint64_t sent() const override { return completed(readyOnGame_.Get()) / kParts; }
    std::uint64_t released() const override {
        const UINT64 other = completed(frames_->received());
        return back_ ? std::min(other, completed(back_->received())) : other;
    }
    void holdGameUntilSent(std::uint64_t seq) override { game_.waitFor(readyOnGame_.Get(), signalOf(seq, kParts - 1)); }

    std::uint64_t arrived() const override { return (completed(readyOnOutput_.Get()) + kParts - 1) / kParts; }
    void notifyWhenArrived(std::uint64_t seq, HANDLE event) override { HR(readyOnOutput_->SetEventOnCompletion(signalOf(seq, kDepth), event)); }
    bool receive(std::size_t slot, std::uint64_t seq, std::size_t frame, std::uint64_t value) override;

    double receiveMs(std::size_t frame) const override;

    void drain() override;

private:
    enum Part : unsigned { kDepth, kMotion, kHudless, kColor, kParts };
    static UINT64 signalOf(std::uint64_t seq, unsigned part) { return (seq - 1) * kParts + part + 1; }
    struct Slot {
        std::array<Commands, kParts> send, receive;
        Commands back;
        std::optional<FrameInputs> inputs;
    };
    bool prepareInputs(const FrameInputs& inputs);
    bool prepareHudless();

    GameQueue& game_;
    const std::shared_ptr<OutputFrames> frames_, back_;
    const std::vector<ID3D12Resource*> buffers_;
    const GameInputs& inputs_;
    const SharedTextures color_;
    // Los crea el hilo del juego antes de publicar el primer slot que los usa; después no cambian.
    std::unique_ptr<const SharedBuffers> data_;
    std::unique_ptr<const SharedTextures> hudless_;
    bool inputsFailed_ = false, inputsTooBig_ = false, hudlessFailed_ = false;
    ComPtr<ID3D12CommandQueue> sendQueue_, receiveQueue_, backQueue_;
    std::vector<Slot> slots_;
    std::unique_ptr<const CopyTimer> receiveTimer_;     // un lugar por parte de cada frame
    std::vector<std::array<bool, kParts>> receivedParts_;  // las que llevó ese frame la última vez
    ComPtr<ID3D12Fence> readyOnGame_, readyOnOutput_;
};
