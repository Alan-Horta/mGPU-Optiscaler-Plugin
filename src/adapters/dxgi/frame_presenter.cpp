#include "adapters/dxgi/frame_presenter.h"

FramePresenter::FramePresenter(SecondGpuOutput& output, std::shared_ptr<const OutputFrames> frames, std::size_t count)
    : output_(output), frames_(std::move(frames)), lists_(count) {
    for (Lists& l : lists_) {
        for (Commands& c : l) c.create(output_.device(), D3D12_COMMAND_LIST_TYPE_DIRECT);
    }
}

bool FramePresenter::present(std::size_t frame, unsigned image, const PresentMode& mode) {
    const FrameImages& images = (*frames_)[frame];
    Commands& c = lists_[frame][image];
    ID3D12Resource* const target = output_.backbuffer();
    c.begin();
    const auto in = transition(target, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_DEST);
    c.list->ResourceBarrier(1, &in);
    c.list->CopyResource(target, image == kRealImage ? images.real.Get() : images.generated[image - 1].Get());
    const auto out = transition(target, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PRESENT);
    c.list->ResourceBarrier(1, &out);
    c.submit(output_.queue());
    return output_.present(mode);
}
