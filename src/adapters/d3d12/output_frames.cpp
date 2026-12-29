#include "adapters/d3d12/output_frames.h"

#include "common/log.h"

#include <algorithm>

OutputFrames::OutputFrames(ID3D12Device* device, DXGI_FORMAT format, ImageSize size, std::size_t count)
    : device_(device), format_(format), size_(size), frames_(count) {
    for (FrameImages& f : frames_) f.real = createTexture(device, format, size.width, size.height, D3D12_RESOURCE_STATE_COMMON);
    HR(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&received_)));
    HR(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&ready_)));
    HR(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&shown_)));
}

bool OutputFrames::prepareGeneration(std::size_t frame, ImageSize depth, ImageSize motion) {
    if (failed_) return false;
    FrameImages& f = frames_[frame];
    const auto fit = [&](ComPtr<ID3D12Resource>& texture, DXGI_FORMAT format, ImageSize size) {
        if (texture) {
            const auto d = texture->GetDesc();
            if (d.Width >= size.width && d.Height >= size.height) return;
            size = {std::max(size.width, static_cast<UINT>(d.Width)), std::max(size.height, d.Height)};
        }
        texture = createTexture(device_.Get(), format, size.width, size.height, D3D12_RESOURCE_STATE_COMMON);
    };
    try {
        if (!f.generated)
            f.generated = createTexture(device_.Get(), format_, size_.width, size_.height, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
        fit(f.depth, GameInputs::kDepthFormat, depth);
        fit(f.motion, GameInputs::kMotionFormat, motion);
        return true;
    } catch (const std::exception& e) {
        failed_ = true;
        logLine("ERROR, no se puede generar: %s", e.what());
        return false;
    }
}
