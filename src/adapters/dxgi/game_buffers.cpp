#include "adapters/dxgi/game_buffers.h"

namespace {

// Sin lista de formatos: con ella, una vista de formato DXGI_FORMAT_UNKNOWN ("el del buffer") hace perder la GPU.
// Una swapchain normal la admite, igual que las vistas sRGB, y así también.
ComPtr<ID3D12Resource> createImage(ID3D12Device* gameDevice, const D3D12_RESOURCE_DESC& desc) {
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    ComPtr<ID3D12Resource> image;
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
