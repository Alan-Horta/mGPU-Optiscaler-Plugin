// Manda generar en la cola de cómputo de la GPU que presenta. Es otra cola para que generar un frame
// no detenga la copia a pantalla del anterior.
//
// Crear el generador tarda alrededor de un segundo: se hace en un hilo aparte, con imágenes propias,
// y mientras tanto los frames pasan sin generar.
#pragma once

#include "adapters/d3d12/interpolator.h"
#include "ports/generator.h"

#include <atomic>
#include <thread>

class GenerationStage final : public Generator {
public:
    GenerationStage(std::shared_ptr<const OutputFrames> frames, std::size_t count, InterpolatorFactory factory);
    ~GenerationStage() override;

    bool prepare(std::size_t frame, const FrameInputs* inputs, bool follows, std::uint64_t value) override;
    std::uint64_t ready() const override { return completed(frames_->ready()); }
    void notifyWhenReady(std::uint64_t value, HANDLE event) override { HR(frames_->ready()->SetEventOnCompletion(value, event)); }
    void drain() override;

private:
    enum class State { Idle, Creating, Ready, Failed };
    bool canRecord(const FrameInputs& inputs);
    void create(FrameInputs inputs);

    const std::shared_ptr<const OutputFrames> frames_;
    const InterpolatorFactory factory_;
    ComPtr<ID3D12CommandQueue> queue_;
    std::vector<Commands> lists_;  // una por frame, del mismo dueño
    std::atomic<State> state_ = State::Idle;
    // Del hilo que lo crea hasta que state_ pasa a Ready; después, del que genera.
    std::unique_ptr<Interpolator> interpolator_;
    std::thread creates_;
    bool hasPrevious_ = false;
};
