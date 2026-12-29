#include "adapters/dxgi/game_buffers.h"

#include "common/log.h"

namespace {

// Una swapchain normal deja ver sus buffers con y sin sRGB.
std::vector<DXGI_FORMAT> viewFormats(DXGI_FORMAT format) {
    if (format == DXGI_FORMAT_R8G8B8A8_UNORM) return {format, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB};
    if (format == DXGI_FORMAT_B8G8R8A8_UNORM) return {format, DXGI_FORMAT_B8G8R8A8_UNORM_SRGB};
    return {};
}

ComPtr<ID3D12Resource> createImage(ID3D12Device* gameDevice, const D3D12_RESOURCE_DESC& desc) {
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    ComPtr<ID3D12Resource> image;
    const auto formats = viewFormats(desc.Format);
    D3D12_FEATURE_DATA_D3D12_OPTIONS12 options{};
    ComPtr<ID3D12Device10> device;
    if (!formats.empty() && SUCCEEDED(gameDevice->QueryInterface(IID_PPV_ARGS(&device))) &&
        SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS12, &options, sizeof(options))) &&
        options.RelaxedFormatCastingSupported) {
        D3D12_RESOURCE_DESC1 d{};
        d.Dimension = desc.Dimension;
        d.Width = desc.Width;
        d.Height = desc.Height;
        d.DepthOrArraySize = desc.DepthOrArraySize;
        d.MipLevels = desc.MipLevels;
        d.Format = desc.Format;
        d.SampleDesc = desc.SampleDesc;
        d.Flags = desc.Flags;
        if (SUCCEEDED(device->CreateCommittedResource3(&heap, D3D12_HEAP_FLAG_NONE, &d, D3D12_BARRIER_LAYOUT_COMMON, nullptr, nullptr,
                                                       static_cast<UINT32>(formats.size()), formats.data(), IID_PPV_ARGS(&image)))) {
            return image;
        }
    }
    if (!formats.empty()) logLine("AVISO: los buffers del juego no admiten vistas sRGB en este sistema");
    HR(gameDevice->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_PRESENT, nullptr, IID_PPV_ARGS(&image)));
    return image;
}

}  // namespace

void GameBuffers::create(ID3D12Device* device, const DXGI_SWAP_CHAIN_DESC1& desc) {
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    rd.Width = desc.Width;
    rd.Height = desc.Height;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.Format = desc.Format;
    rd.SampleDesc.Count = 1;
    rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    if (desc.BufferUsage & DXGI_USAGE_UNORDERED_ACCESS) rd.Flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    std::vector<Buffer> buffers(desc.BufferCount);
    for (Buffer& b : buffers) {
        b.image = createImage(device, rd);
        b.image->SetName(L"mgpu-xefg buffer del juego");
    }
    buffers_ = std::move(buffers);
    index_ = 0;
}

std::vector<ID3D12Resource*> GameBuffers::images() const {
    std::vector<ID3D12Resource*> all;
    for (const Buffer& b : buffers_) all.push_back(b.image.Get());
    return all;
}
