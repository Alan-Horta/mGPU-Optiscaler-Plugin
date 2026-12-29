#include "adapters/d3d12_cross_adapter/shared_textures.h"

#include "common/handle.h"

#include <algorithm>

SharedTextures::SharedTextures(ID3D12Device* game, ID3D12Device* output, DXGI_FORMAT format, UINT64 width, UINT height, std::size_t slots)
    : textures_(slots) {
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    rd.Width = width;
    rd.Height = height;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.Format = format;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_CROSS_ADAPTER;
    const auto a = game->GetResourceAllocationInfo(0, 1, &rd);
    const auto b = output->GetResourceAllocationInfo(0, 1, &rd);
    if (a.SizeInBytes == UINT64_MAX || b.SizeInBytes == UINT64_MAX) {
        throw HrError(E_INVALIDARG, "un driver rechaza la textura compartida, formato " + std::to_string(format));
    }
    const UINT64 alignment = std::max(a.Alignment, b.Alignment);
    const UINT64 stride = (std::max(a.SizeInBytes, b.SizeInBytes) + alignment - 1) / alignment * alignment;

    D3D12_HEAP_DESC hd{};
    hd.SizeInBytes = stride * slots;
    hd.Properties.Type = D3D12_HEAP_TYPE_DEFAULT;
    hd.Alignment = alignment;
    hd.Flags = D3D12_HEAP_FLAG_SHARED | D3D12_HEAP_FLAG_SHARED_CROSS_ADAPTER;
    HR(game->CreateHeap(&hd, IID_PPV_ARGS(&heapOnGame_)));
    openOnOther(game, heapOnGame_.Get(), output, IID_PPV_ARGS(&heapOnOutput_));
    for (std::size_t i = 0; i < slots; ++i) {
        Pair& t = textures_[i];
        HR(game->CreatePlacedResource(heapOnGame_.Get(), stride * i, &rd, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&t.onGame)));
        HR(output->CreatePlacedResource(heapOnOutput_.Get(), stride * i, &rd, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&t.onOutput)));
    }
}

void openOnOther(ID3D12Device* owner, ID3D12DeviceChild* object, ID3D12Device* other, REFIID id, void** opened) {
    HANDLE raw = nullptr;
    HR(owner->CreateSharedHandle(object, nullptr, GENERIC_ALL, nullptr, &raw));
    const Handle handle(raw);
    HR(other->OpenSharedHandle(raw, id, opened));
}
