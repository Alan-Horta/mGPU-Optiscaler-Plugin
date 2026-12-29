#include "adapters/d3d12/generation_stage.h"

#include "common/log.h"

#include <algorithm>

namespace {

ComPtr<ID3D12CommandQueue> computeQueue(ID3D12Device* device) {
    D3D12_COMMAND_QUEUE_DESC qd{};
    qd.Type = D3D12_COMMAND_LIST_TYPE_COMPUTE;
    ComPtr<ID3D12CommandQueue> queue;
    HR(device->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue)));
    return queue;
}

}  // namespace

GenerationStage::GenerationStage(std::shared_ptr<OutputFrames> frames, std::size_t count, InterpolatorFactory factory)
    : frames_(std::move(frames)), factory_(std::move(factory)), queue_(computeQueue(frames_->device())), lists_(count) {
    for (auto& lists : lists_) {
        for (Commands& c : lists) c.create(frames_->device(), D3D12_COMMAND_LIST_TYPE_COMPUTE);
    }
}

GenerationStage::~GenerationStage() {
    if (creates_.joinable()) creates_.join();
}

void GenerationStage::drain() {
    if (creates_.joinable()) creates_.join();
    drainQueue(frames_->device(), queue_.Get(), "cola que genera");
}

unsigned GenerationStage::prepare(std::size_t frame, const FrameInputs* inputs, bool follows, unsigned wanted, std::uint64_t value) {
    HR(queue_->Wait(frames_->received(), value));
    unsigned generated = 0;
    if (inputs && canRecord(*inputs) && (wanted = frames_->prepareGenerated(frame, wanted)) > 0) {
        // Si algo falla se siguen mostrando los reales: la lista no se envía y el real queda como llegó.
        try {
            for (unsigned i = 0; i < wanted; ++i) {
                Commands& c = lists_[frame][i];
                c.begin();
                interpolator_->record(c.list.Get(), (*frames_)[frame], *inputs, follows && hasPrevious_, i, wanted);
                c.submit(queue_.Get());
                if (i + 1 < wanted) HR(queue_->Signal(frames_->ready(), signalOf(value, i + 1)));
            }
            hasPrevious_ = true;
            if (interpolator_->succeeded()) generated = wanted;
        } catch (const std::exception& e) {
            logLine("ERROR, se deja de generar: %s", e.what());
            state_ = State::Failed;
        }
    } else {
        hasPrevious_ = false;
    }
    HR(queue_->Signal(frames_->ready(), signalOf(value, kRealImage)));
    return generated;
}

bool GenerationStage::canRecord(const FrameInputs& inputs) {
    if (state_ == State::Idle) {
        state_ = State::Creating;
        creates_ = std::thread([this, inputs] { create(inputs); });
    }
    return state_ == State::Ready;
}

// Unos frames de mentira hacen que compile todo lo que usará con los de verdad, en 2x y en 3x.
void GenerationStage::create(FrameInputs inputs) {
    try {
        SetThreadDescription(GetCurrentThread(), L"mgpu-xefg crea el generador");
        ID3D12Device* const device = frames_->device();
        auto interpolator = factory_(device);
        OutputFrames images(device, frames_->format(), frames_->size(), 1);
        const unsigned fits = images.prepareGenerated(0, kMaxGenerated);
        if (!fits || !images.prepareGeneration(0, inputs.depth, inputs.motion)) throw HrError(E_OUTOFMEMORY, "sin memoria para preparar el generador");
        const auto queue = computeQueue(device);
        Commands c;
        c.create(device, D3D12_COMMAND_LIST_TYPE_COMPUTE);
        for (unsigned frame = 0; frame <= fits; ++frame) {
            const bool follows = frame > 0;  // el primero no tiene par
            const unsigned count = std::max(1u, frame);
            for (unsigned i = 0; i < count; ++i) {
                c.begin();
                interpolator->record(c.list.Get(), images[0], inputs, follows, i, count);
                c.submit(queue.Get());
                drainQueue(device, queue.Get(), "preparación del generador");
            }
            if (follows && !interpolator->succeeded()) logLine("ERROR, el generador no generó en la preparación; se sigue intentando");
        }
        interpolator_ = std::move(interpolator);
        state_ = State::Ready;
        logLine("generador listo");
    } catch (const std::exception& e) {
        logLine("ERROR, no se generan frames: %s", e.what());
        state_ = State::Failed;
    }
}
