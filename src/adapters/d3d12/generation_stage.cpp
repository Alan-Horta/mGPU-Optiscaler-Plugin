#include "adapters/d3d12/generation_stage.h"

#include "common/log.h"

namespace {

ComPtr<ID3D12CommandQueue> computeQueue(ID3D12Device* device) {
    D3D12_COMMAND_QUEUE_DESC qd{};
    qd.Type = D3D12_COMMAND_LIST_TYPE_COMPUTE;
    ComPtr<ID3D12CommandQueue> queue;
    HR(device->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue)));
    return queue;
}

}  // namespace

GenerationStage::GenerationStage(std::shared_ptr<const OutputFrames> frames, std::size_t count, InterpolatorFactory factory)
    : frames_(std::move(frames)), factory_(std::move(factory)), queue_(computeQueue(frames_->device())), lists_(count) {
    for (Commands& c : lists_) c.create(frames_->device(), D3D12_COMMAND_LIST_TYPE_COMPUTE);
}

GenerationStage::~GenerationStage() {
    if (creates_.joinable()) creates_.join();
}

void GenerationStage::drain() {
    if (creates_.joinable()) creates_.join();
    drainQueue(frames_->device(), queue_.Get(), "cola que genera");
}

bool GenerationStage::prepare(std::size_t frame, const FrameInputs* inputs, bool follows, std::uint64_t value) {
    HR(queue_->Wait(frames_->received(), value));
    bool generated = false;
    if (inputs && canRecord(*inputs)) {
        // Si algo falla se siguen mostrando los reales: la lista no se envía y el frame queda como llegó.
        try {
            Commands& c = lists_[frame];
            c.begin();
            const bool recorded = interpolator_->record(c.list.Get(), (*frames_)[frame], *inputs, follows && hasPrevious_);
            c.submit(queue_.Get());
            hasPrevious_ = true;
            generated = recorded;
        } catch (const std::exception& e) {
            logLine("ERROR, se deja de generar: %s", e.what());
            state_ = State::Failed;
        }
    } else {
        hasPrevious_ = false;
    }
    HR(queue_->Signal(frames_->ready(), value));
    return generated;
}

bool GenerationStage::canRecord(const FrameInputs& inputs) {
    if (state_ == State::Idle) {
        state_ = State::Creating;
        creates_ = std::thread([this, inputs] { create(inputs); });
    }
    return state_ == State::Ready;
}

// Dos frames de mentira hacen que compile todo lo que usará con los de verdad.
void GenerationStage::create(FrameInputs inputs) {
    try {
        SetThreadDescription(GetCurrentThread(), L"mgpu-xefg crea el generador");
        ID3D12Device* const device = frames_->device();
        auto interpolator = factory_(device);
        OutputFrames images(device, frames_->format(), frames_->size(), 1);
        if (!images.prepareGeneration(0, inputs.depth, inputs.motion)) throw HrError(E_OUTOFMEMORY, "sin memoria para preparar el generador");
        const auto queue = computeQueue(device);
        Commands c;
        c.create(device, D3D12_COMMAND_LIST_TYPE_COMPUTE);
        for (const bool follows : {false, true}) {
            c.begin();
            if (!interpolator->record(c.list.Get(), images[0], inputs, follows) && follows) logLine("ERROR, el generador no generó en la preparación; se sigue intentando");
            c.submit(queue.Get());
            drainQueue(device, queue.Get(), "preparación del generador");
        }
        interpolator_ = std::move(interpolator);
        state_ = State::Ready;
        logLine("generador listo");
    } catch (const std::exception& e) {
        logLine("ERROR, no se generan frames: %s", e.what());
        state_ = State::Failed;
    }
}
