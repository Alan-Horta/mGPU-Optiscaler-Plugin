#include "adapters/d3d12_cross_adapter/frame_transport.h"

#include "common/log.h"

namespace {

D3D12_BOX boxOf(ImageSize s) { return {0, 0, 0, s.width, s.height, 1}; }

SharedTextures shareLike(ID3D12Device* game, ID3D12Device* output, ID3D12Resource* image, std::size_t slots) {
    const D3D12_RESOURCE_DESC d = image->GetDesc();
    return {game, output, d.Format, d.Width, d.Height, slots};
}

}  // namespace

FrameTransport::FrameTransport(GameQueue& gameQueue, std::shared_ptr<OutputFrames> frames, std::vector<ID3D12Resource*> buffers, const GameInputs& inputs,
                               std::size_t slots)
    : game_(gameQueue),
      frames_(std::move(frames)),
      buffers_(std::move(buffers)),
      inputs_(inputs),
      color_(shareLike(game_.device(), frames_->device(), buffers_.at(0), slots)),
      slots_(slots) {
    ID3D12Device* const game = game_.device();
    ID3D12Device* const output = frames_->device();
    HR(game->CreateFence(0, D3D12_FENCE_FLAG_SHARED | D3D12_FENCE_FLAG_SHARED_CROSS_ADAPTER, IID_PPV_ARGS(&readyOnGame_)));
    openOnOther(game, readyOnGame_.Get(), output, IID_PPV_ARGS(&readyOnOutput_));

    D3D12_COMMAND_QUEUE_DESC qd{};
    qd.Type = D3D12_COMMAND_LIST_TYPE_COPY;
    qd.Priority = D3D12_COMMAND_QUEUE_PRIORITY_HIGH;
    HR(game->CreateCommandQueue(&qd, IID_PPV_ARGS(&sendQueue_)));
    HR(output->CreateCommandQueue(&qd, IID_PPV_ARGS(&receiveQueue_)));
    for (Slot& s : slots_) {
        s.send.create(game, D3D12_COMMAND_LIST_TYPE_COPY);
        s.receive.create(output, D3D12_COMMAND_LIST_TYPE_COPY);
    }
}

// Solo al llegar los primeros datos: sin generación no se gasta esa memoria. Si falla, el color sigue.
bool FrameTransport::prepareInputs() {
    if (shared_) return true;
    if (inputsFailed_) return false;
    try {
        ID3D12Device* const game = game_.device();
        ID3D12Device* const output = frames_->device();
        const auto [w, h] = inputs_.max();
        shared_.reset(new SharedInputs{{game, output, GameInputs::kDepthFormat, w, h, slots_.size()},
                                       {game, output, GameInputs::kMotionFormat, w, h, slots_.size()}});
        logLine("la profundidad y los vectores cruzan a la GPU que presenta");
        return true;
    } catch (const std::exception& e) {
        inputsFailed_ = true;
        logLine("ERROR, la profundidad y los vectores no cruzan: %s", e.what());
        return false;
    }
}

bool FrameTransport::send(std::size_t slot, const FramePacket& packet, std::uint64_t seq) {
    Slot& s = slots_[slot];
    s.inputs = packet.inputs && prepareInputs() ? packet.inputs : std::nullopt;
    s.send.begin();
    ID3D12GraphicsCommandList* const list = s.send.list.Get();
    list->CopyResource(color_.onGame(slot), buffers_[packet.buffer]);
    if (s.inputs) {
        const D3D12_BOX depth = boxOf(s.inputs->depth), motion = boxOf(s.inputs->motion);
        copyRegion(list, shared_->depth.onGame(slot), inputs_.depth(s.inputs->image), &depth);
        copyRegion(list, shared_->motion.onGame(slot), inputs_.motion(s.inputs->image), &motion);
    }
    HR(sendQueue_->Wait(game_.drawn(), seq));
    s.send.submit(sendQueue_.Get());
    HR(sendQueue_->Signal(readyOnGame_.Get(), seq));
    return s.inputs.has_value();
}

bool FrameTransport::receive(std::size_t slot, std::size_t frame, std::uint64_t value) {
    Slot& s = slots_[slot];
    const bool withInputs = s.inputs && frames_->prepareGeneration(frame, s.inputs->depth, s.inputs->motion);
    const FrameImages& to = (*frames_)[frame];
    s.receive.begin();
    ID3D12GraphicsCommandList* const list = s.receive.list.Get();
    list->CopyResource(to.real.Get(), color_.onOutput(slot));
    if (withInputs) {
        const D3D12_BOX depth = boxOf(s.inputs->depth), motion = boxOf(s.inputs->motion);
        copyRegion(list, to.depth.Get(), shared_->depth.onOutput(slot), &depth);
        copyRegion(list, to.motion.Get(), shared_->motion.onOutput(slot), &motion);
    }
    s.receive.submit(receiveQueue_.Get());
    HR(receiveQueue_->Signal(frames_->received(), value));
    return withInputs;
}

void FrameTransport::drain() {
    drainQueue(game_.device(), sendQueue_.Get(), "copia de la GPU del juego");
    drainQueue(frames_->device(), receiveQueue_.Get(), "copia de la GPU que presenta");
}
