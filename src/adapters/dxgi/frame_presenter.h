// Pone en pantalla las imágenes de OutputFrames. Solo lo usa el hilo que presenta.
//
// Si presenta la GPU del juego, tras cada Present le manda un trabajo mínimo. Sin él, unas imágenes salen a los 0.4 ms y
// otras a los 2.5, según la ocupe el juego o no. Medido en una RTX 3080: la desviación baja de 1.0-1.6 ms a 0.3-0.5. Una
// lista vacía o un fence no sirven; una marca de tiempo sí, y es lo más barato. La causa es del driver: no se conoce.
#pragma once

#include "adapters/d3d12/output_frames.h"
#include "adapters/dxgi/second_gpu_output.h"
#include "ports/presenter.h"

#include <memory>

class FramePresenter final : public Presenter {
public:
    // output tiene que vivir más que él.
    FramePresenter(SecondGpuOutput& output, std::shared_ptr<const OutputFrames> frames, std::size_t count, bool onGameGpu = false);

    bool waitTurn(HANDLE stop) override { return output_.waitTurn(stop); }
    bool present(std::size_t frame, unsigned image, const PresentMode& mode) override;
    void release(std::uint64_t value) override { HR(output_.queue()->Signal(frames_->shown(), value)); }
    std::uint64_t released() const override { return completed(frames_->shown()); }
    void drain() override { drainQueue(output_.device(), output_.queue(), "presenting GPU"); }

private:
    // Del mismo dueño que el frame.
    using Lists = std::array<Commands, 1 + kMaxGenerated>;  // una por imagen: el real y las generadas
    SecondGpuOutput& output_;
    const std::shared_ptr<const OutputFrames> frames_;
    std::vector<Lists> lists_;
    // El trabajo mínimo, grabado una sola vez. Uno por imagen: la cola ya terminó con él cuando el frame vuelve a usarse,
    // porque release() se señala después. Vacío si no hace falta.
    std::vector<Lists> after_;
    ComPtr<ID3D12QueryHeap> stamp_;  // no se lee
};
