// Pone en pantalla las imágenes de OutputFrames. Solo lo usa el hilo que presenta.
#pragma once

#include "adapters/d3d12/output_frames.h"
#include "adapters/dxgi/second_gpu_output.h"
#include "ports/presenter.h"

#include <memory>

class FramePresenter final : public Presenter {
public:
    // output tiene que vivir más que él.
    FramePresenter(SecondGpuOutput& output, std::shared_ptr<const OutputFrames> frames, std::size_t count);

    bool waitTurn(HANDLE stop) override { return output_.waitTurn(stop); }
    bool present(std::size_t frame, unsigned image, const PresentMode& mode) override;
    void release(std::uint64_t value) override { HR(output_.queue()->Signal(frames_->shown(), value)); }
    std::uint64_t released() const override { return completed(frames_->shown()); }
    void drain() override { drainQueue(output_.device(), output_.queue(), "GPU que presenta"); }

private:
    // Del mismo dueño que el frame.
    using Lists = std::array<Commands, 1 + kMaxGenerated>;  // una por imagen: el real y las generadas
    SecondGpuOutput& output_;
    const std::shared_ptr<const OutputFrames> frames_;
    std::vector<Lists> lists_;
};
