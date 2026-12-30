#include "adapters/d3d12_cross_adapter/shared_buffers.h"

#include "adapters/d3d12/data_formats.h"
#include "adapters/d3d12_cross_adapter/shared_textures.h"

namespace {

constexpr UINT64 alignUp(UINT64 value, UINT64 to) { return (value + to - 1) / to * to; }

D3D12_TEXTURE_COPY_LOCATION inBuffer(ID3D12Resource* buffer, const BufferImage& at) {
    D3D12_TEXTURE_COPY_LOCATION l{buffer, D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, {}};
    l.PlacedFootprint = {at.offset, {at.format, at.size.width, at.size.height, 1, at.rowPitch()}};
    return l;
}

void copyImage(ID3D12GraphicsCommandList* list, const D3D12_TEXTURE_COPY_LOCATION& to, const D3D12_TEXTURE_COPY_LOCATION& from, ImageSize size) {
    const D3D12_BOX box{0, 0, 0, size.width, size.height, 1};
    list->CopyTextureRegion(&to, 0, 0, 0, &from, &box);
}

}  // namespace

UINT BufferImage::rowPitch() const { return static_cast<UINT>(alignUp(UINT64{size.width} * bytesPerPixel(format), D3D12_TEXTURE_DATA_PITCH_ALIGNMENT)); }

UINT64 BufferImage::end() const { return alignUp(offset + UINT64{rowPitch()} * size.height, D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT); }

SharedBuffers::SharedBuffers(ID3D12Device* game, ID3D12Device* output, UINT64 bytes, std::size_t slots)
    : bytes_(alignUp(bytes, D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT)), buffers_(slots) {
    const UINT64 stride = bytes_;
    D3D12_HEAP_DESC hd{};
    hd.SizeInBytes = stride * slots;
    hd.Properties.Type = D3D12_HEAP_TYPE_DEFAULT;
    hd.Flags = D3D12_HEAP_FLAG_SHARED | D3D12_HEAP_FLAG_SHARED_CROSS_ADAPTER;  // con ALLOW_ONLY_BUFFERS, CreateHeap da E_INVALIDARG
    HR(game->CreateHeap(&hd, IID_PPV_ARGS(&heapOnGame_)));
    openOnOther(game, heapOnGame_.Get(), output, IID_PPV_ARGS(&heapOnOutput_));

    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width = stride;
    rd.Height = rd.DepthOrArraySize = rd.MipLevels = 1;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_CROSS_ADAPTER;
    for (std::size_t i = 0; i < slots; ++i) {
        Pair& b = buffers_[i];
        HR(game->CreatePlacedResource(heapOnGame_.Get(), stride * i, &rd, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&b.onGame)));
        HR(output->CreatePlacedResource(heapOnOutput_.Get(), stride * i, &rd, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&b.onOutput)));
    }
}

void copyToBuffer(ID3D12GraphicsCommandList* list, ID3D12Resource* buffer, const BufferImage& at, ID3D12Resource* texture) {
    copyImage(list, inBuffer(buffer, at), {texture, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}, at.size);
}

void copyFromBuffer(ID3D12GraphicsCommandList* list, ID3D12Resource* texture, ID3D12Resource* buffer, const BufferImage& at) {
    copyImage(list, {texture, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}, inBuffer(buffer, at), at.size);
}
