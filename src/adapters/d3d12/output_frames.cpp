#include "adapters/d3d12/output_frames.h"

#include "adapters/d3d12/data_formats.h"
#include "common/log.h"

#include <algorithm>

OutputFrames::OutputFrames(ID3D12Device* device, DXGI_FORMAT format, ImageSize size, std::size_t count)
    : device_(device), format_(format), size_(size), frames_(count) {
    for (FrameImages& f : frames_) f.real = createTexture(device, format, size.width, size.height, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS);
    HR(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&received_)));
    HR(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&ready_)));
    HR(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&shown_)));
}

template <class F>
bool OutputFrames::attempt(F&& create) {
    try {
        create();
        return true;
    } catch (const std::exception& e) {
        logLine("ERROR, not enough memory to generate: %s", e.what());
        return false;
    }
}

bool OutputFrames::prepareGeneration(std::size_t frame, const FrameInputs& inputs) {
    const auto fit = [&](ComPtr<ID3D12Resource>& texture, DataFormat data, ImageSize size) {
        const DXGI_FORMAT format = dxgiOf(data);
        if (texture) {
            const auto d = texture->GetDesc();
            if (d.Format == format && d.Width >= size.width && d.Height >= size.height) return;
            size = {std::max(size.width, static_cast<UINT>(d.Width)), std::max(size.height, d.Height)};
        }
        texture = createTexture(device_.Get(), format, size.width, size.height, D3D12_RESOURCE_STATE_COMMON);
    };
    if (failed_) return false;
    failed_ = !attempt([&] {
        fit(frames_[frame].depth, inputs.depthFormat, inputs.depth);
        fit(frames_[frame].motion, inputs.motionFormat, inputs.motion);
    });
    return !failed_;
}

bool OutputFrames::prepareHudless() {
    if (frames_[0].hudless) return true;
    if (hudlessFailed_) return false;
    std::vector<ComPtr<ID3D12Resource>> images(frames_.size());
    hudlessFailed_ = !attempt([&] {
        for (auto& image : images) image = createTexture(device_.Get(), format_, size_.width, size_.height, D3D12_RESOURCE_STATE_COMMON);
    });
    if (hudlessFailed_) return false;
    for (std::size_t i = 0; i < images.size(); ++i) frames_[i].hudless = std::move(images[i]);
    return true;
}

unsigned OutputFrames::prepareGenerated(std::size_t frame, unsigned count) {
    for (unsigned i = 0; i < std::min(count, fits_); ++i) {
        auto& image = frames_[frame].generated[i];
        if (image) continue;
        if (!attempt([&] { image = createTexture(device_.Get(), format_, size_.width, size_.height, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS); })) fits_ = i;
    }
    return std::min(count, fits_);
}
