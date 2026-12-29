#include "adapters/dxgi/frame_presenter.h"

FramePresenter::FramePresenter(SecondGpuOutput& output, std::shared_ptr<const OutputFrames> frames, std::size_t count)
    : output_(output), frames_(std::move(frames)), lists_(count) {
    for (Lists& l : lists_) {
        l.real.create(output_.device(), D3D12_COMMAND_LIST_TYPE_DIRECT);
        l.generated.create(output_.device(), D3D12_COMMAND_LIST_TYPE_DIRECT);
    }
}

bool FramePresenter::present(std::size_t frame, FrameImage image, const PresentMode& mode) {
    const bool real = image == FrameImage::Real;
    const FrameImages& images = (*frames_)[frame];
    Commands& c = real ? lists_[frame].real : lists_[frame].generated;
    ID3D12Resource* const target = output_.backbuffer();
    c.begin();
    const auto in = transition(target, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_DEST);
    c.list->ResourceBarrier(1, &in);
    c.list->CopyResource(target, real ? images.real.Get() : images.generated.Get());
    const auto out = transition(target, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PRESENT);
    c.list->ResourceBarrier(1, &out);
    c.submit(output_.queue());
    return output_.present(mode);
}
