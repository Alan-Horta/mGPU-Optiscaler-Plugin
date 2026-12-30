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
    GenerationStage(std::shared_ptr<OutputFrames> frames, std::size_t count, InterpolatorFactory factory);
    ~GenerationStage() override;

    Generation prepare(std::size_t frame, const FrameInputs* inputs, bool follows, Generation wanted, std::uint64_t value) override;
    std::uint64_t received() const override { return completed(frames_->received()); }
    std::uint64_t ready() const override { return (completed(frames_->ready()) + kMaxGenerated - 1) / kMaxGenerated; }
    std::uint64_t finished() const override { return completed(frames_->ready()) / kMaxGenerated; }
    bool isReady(std::uint64_t value, unsigned image) const override {
        return image == kRealImage ? received() >= value : completed(frames_->ready()) >= signalOf(value, image);
    }
    void notifyWhenReady(std::uint64_t value, unsigned image, HANDLE event) override {
        if (image == kRealImage) HR(frames_->received()->SetEventOnCompletion(value, event));
        else HR(frames_->ready()->SetEventOnCompletion(signalOf(value, image), event));
    }
    void notifyWhenFinished(std::uint64_t value, HANDLE event) override { HR(frames_->ready()->SetEventOnCompletion(lastSignalOf(value), event)); }
    double workMs(std::size_t frame) const override;
    void drain() override;

private:
    enum class State { Idle, Creating, Ready, Failed };
    // Cada frame tiene kMaxGenerated valores del fence ready, uno por imagen generada. Al terminar se señala siempre el
    // último: si se generaron menos, cubre los que sobran.
    static std::uint64_t signalOf(std::uint64_t value, unsigned generated) { return (value - 1) * kMaxGenerated + generated; }
    static std::uint64_t lastSignalOf(std::uint64_t value) { return value * kMaxGenerated; }
    bool canRecord(const FrameInputs& inputs);
    void create(FrameInputs inputs);

    const std::shared_ptr<OutputFrames> frames_;
    const InterpolatorFactory factory_;
    ComPtr<ID3D12CommandQueue> queue_;
    std::vector<std::array<Commands, kMaxGenerated>> lists_;  // una por imagen, del dueño del frame
    // Dos marcas de tiempo por frame, al empezar y al terminar; las escribe la GPU y son del dueño del frame.
    ComPtr<ID3D12QueryHeap> stamps_;
    ComPtr<ID3D12Resource> stampsRead_;
    const UINT64* stampsData_ = nullptr;
    UINT64 stampsPerSecond_ = 0;
    std::atomic<State> state_ = State::Idle;
    // Del hilo que lo crea hasta que state_ pasa a Ready; después, del que genera.
    std::unique_ptr<Interpolator> interpolator_;
    bool canGoAhead_ = false;
    std::thread creates_;
    bool hasPrevious_ = false;
};
