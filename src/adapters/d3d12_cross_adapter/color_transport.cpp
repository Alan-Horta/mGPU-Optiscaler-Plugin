#include "color_transport.h"

#include <algorithm>

namespace {

D3D12_RESOURCE_BARRIER transition(ID3D12Resource* r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition = {r, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, from, to};
    return b;
}

}  // namespace

ColorTransport::ColorTransport(ID3D12Device* game, ID3D12Device* output, UINT64 width, UINT height, DXGI_FORMAT format)
    : game_(game), output_(output) {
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
    hd.SizeInBytes = stride * kSlots;
    hd.Properties.Type = D3D12_HEAP_TYPE_DEFAULT;
    hd.Alignment = alignment;
    hd.Flags = D3D12_HEAP_FLAG_SHARED | D3D12_HEAP_FLAG_SHARED_CROSS_ADAPTER;
    HR(game->CreateHeap(&hd, IID_PPV_ARGS(&heapOnGame_)));
    const auto share = [&](ID3D12DeviceChild* object, REFIID id, void** opened) {
        HANDLE raw = nullptr;
        HR(game->CreateSharedHandle(object, nullptr, GENERIC_ALL, nullptr, &raw));
        const Handle handle(raw);
        HR(output->OpenSharedHandle(raw, id, opened));
    };
    share(heapOnGame_.Get(), IID_PPV_ARGS(&heapOnOutput_));
    HR(game->CreateFence(0, D3D12_FENCE_FLAG_SHARED | D3D12_FENCE_FLAG_SHARED_CROSS_ADAPTER, IID_PPV_ARGS(&readyOnGame_)));
    share(readyOnGame_.Get(), IID_PPV_ARGS(&readyOnOutput_));
    HR(output->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&released_)));

    D3D12_COMMAND_QUEUE_DESC qd{};
    qd.Type = D3D12_COMMAND_LIST_TYPE_COPY;
    qd.Priority = D3D12_COMMAND_QUEUE_PRIORITY_HIGH;
    HR(game->CreateCommandQueue(&qd, IID_PPV_ARGS(&copyQueue_)));
    for (UINT i = 0; i < kSlots; ++i) {
        HR(game->CreatePlacedResource(heapOnGame_.Get(), stride * i, &rd, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&onGame_[i])));
        HR(output->CreatePlacedResource(heapOnOutput_.Get(), stride * i, &rd, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&onOutput_[i])));
        sendCommands_[i].create(game, D3D12_COMMAND_LIST_TYPE_COPY);
        receiveCommands_[i].create(output, D3D12_COMMAND_LIST_TYPE_DIRECT);
    }
}

void ColorTransport::send(UINT slot, ID3D12Resource* image, ID3D12Fence* drawn, UINT64 seq) {
    Commands& c = sendCommands_[slot];
    c.begin();
    c.list->CopyResource(onGame_[slot].Get(), image);
    HR(copyQueue_->Wait(drawn, seq));
    c.submit(copyQueue_.Get());
    HR(copyQueue_->Signal(readyOnGame_.Get(), seq));
}

void ColorTransport::receive(UINT slot, ID3D12CommandQueue* queue, ID3D12Resource* target, UINT64 releaseValue) {
    Commands& c = receiveCommands_[slot];
    c.begin();
    const auto in = transition(target, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_DEST);
    c.list->ResourceBarrier(1, &in);
    c.list->CopyResource(target, onOutput_[slot].Get());
    const auto out = transition(target, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PRESENT);
    c.list->ResourceBarrier(1, &out);
    c.submit(queue);
    HR(queue->Signal(released_.Get(), releaseValue));
}
