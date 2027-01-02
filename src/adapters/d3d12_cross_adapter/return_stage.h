// Regresa los generados a la GPU del juego, cuando es ella la que presenta. Envuelve al que genera: para el recorrido, una
// imagen está lista cuando ya regresó.
//
// Cada imagen cruza por una textura que ven las dos GPUs. Un frame usa las mismas en las dos, y tiene un solo dueño a la vez
// (el segundo LatestFrameRing de FramePipeline). Los fences, con los valores de OutputFrames::signalOf:
//   ready de made    lo señala la cola de cómputo: desde ahí la cola de regreso puede leer el generado.
//   returned         lo señala la cola de regreso al dejarlo en la textura compartida: desde ahí la lee la GPU del juego.
//   ready de back    lo señala la cola de copia de la GPU del juego: desde ahí es de la que presenta. Con el último del
//                    frame, ninguna cola de aquí usa ya sus imágenes, en ninguna de las dos GPUs.
// El último valor se señala siempre, también sin generar: si no, el siguiente esperaría para siempre.
// El real no pasa por aquí: lo deja FrameTransport. Ready de back no dice nada de él: en un frame descartado su copia puede
// seguir en marcha. No estorba, porque la misma cola lo vuelve a escribir, en orden, y nadie lo lee antes de received.
#pragma once

#include "adapters/d3d12/output_frames.h"
#include "adapters/d3d12_cross_adapter/copy_timer.h"
#include "adapters/d3d12_cross_adapter/shared_textures.h"
#include "ports/generator.h"

#include <array>
#include <memory>
#include <vector>

class ReturnStage final : public Generator {
public:
    // made: los frames en la GPU que genera. back: los mismos, en la del juego.
    ReturnStage(std::unique_ptr<Generator> generator, std::shared_ptr<OutputFrames> made, std::shared_ptr<OutputFrames> back, std::size_t count);

    Generation prepare(std::size_t frame, const FrameInputs* inputs, bool follows, Generation wanted, std::uint64_t value) override;
    std::uint64_t received() const override { return alive(back_->received()); }
    std::uint64_t ready() const override { return (alive(back_->ready()) + kMaxGenerated - 1) / kMaxGenerated; }
    std::uint64_t finished() const override { return alive(back_->ready()) / kMaxGenerated; }
    bool isReady(std::uint64_t value, unsigned image) const override {
        return image == kRealImage ? received() >= value : alive(back_->ready()) >= OutputFrames::signalOf(value, image);
    }
    void notifyWhenReady(std::uint64_t value, unsigned image, HANDLE event) override {
        if (image == kRealImage) HR(back_->received()->SetEventOnCompletion(value, event));
        else HR(back_->ready()->SetEventOnCompletion(OutputFrames::signalOf(value, image), event));
    }
    void notifyWhenFinished(std::uint64_t value, HANDLE event) override { HR(back_->ready()->SetEventOnCompletion(OutputFrames::lastSignalOf(value), event)); }
    double workMs(std::size_t frame) const override { return generator_->workMs(frame); }
    double returnMs(std::size_t frame) const override { return copiesMs(*outTimer_, frame); }  // llegar tarda menos, en otra GPU
    void drain() override;

private:
    struct Lists {
        Commands out, in;
    };
    // Los fences de back son de la GPU del juego y no se enteran si se pierde la otra: sin preguntarle también a ella, los
    // hilos esperarían para siempre en vez de parar.
    std::uint64_t alive(ID3D12Fence* fence) const {
        completed(made_->ready());
        return completed(fence);
    }
    unsigned prepareImages(std::size_t frame, unsigned count);
    void logTimes(std::size_t frame);
    static std::size_t placeOf(std::size_t frame, unsigned image) { return frame * kMaxGenerated + image - 1; }
    double copiesMs(const CopyTimer& timer, std::size_t frame) const;  // las de todas sus imágenes

    const std::unique_ptr<Generator> generator_;
    const std::shared_ptr<OutputFrames> made_, back_;
    const std::size_t count_;
    // Uno por número de imagen, con un lugar por frame. Se crean al pedir ese multiplicador y ya no cambian.
    std::array<std::unique_ptr<const SharedTextures>, kMaxGenerated> shared_;
    unsigned fits_ = kMaxGenerated;  // lo que falla una vez no se intenta en cada frame
    std::vector<std::array<Lists, kMaxGenerated>> lists_;  // del dueño del frame
    ComPtr<ID3D12CommandQueue> outQueue_, inQueue_;
    ComPtr<ID3D12Fence> returned_, returnedOnGame_;  // el mismo, visto por cada GPU
    std::uint64_t lastSent_ = 0;  // de returned
    std::unique_ptr<const CopyTimer> outTimer_, inTimer_;
    std::vector<unsigned> copies_;  // las que llevó ese frame la última vez
    unsigned timedFrames_ = 0, timedCopies_ = 0;
    double outMs_ = 0, inMs_ = 0;
};
