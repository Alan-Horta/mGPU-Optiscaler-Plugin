#include "adapters/d3d12_cross_adapter/color_transport.h"

#include <algorithm>

namespace {

D3D12_RESOURCE_BARRIER transition(ID3D12Resource* r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition = {r, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, from, to};
    return b;
}

}  // namespace

ColorTransport::ColorTransport(GameQueue& gameQueue, SecondGpuOutput& out, std::vector<ID3D12Resource*> buffers, std::size_t slots)
    : game_(gameQueue), output_(out), buffers_(std::move(buffers)), slots_(slots) {
    ID3D12Device* const game = game_.device();
    ID3D12Device* const output = output_.device();
    const D3D12_RESOURCE_DESC image = buffers_.at(0)->GetDesc();
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    rd.Width = image.Width;
    rd.Height = image.Height;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.Format = image.Format;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_CROSS_ADAPTER;
    const auto a = game->GetResourceAllocationInfo(0, 1, &rd);
    const auto b = output->GetResourceAllocationInfo(0, 1, &rd);
    if (a.SizeInBytes == UINT64_MAX || b.SizeInBytes == UINT64_MAX) {
        throw HrError(E_INVALIDARG, "un driver rechaza la textura compartida, formato " + std::to_string(image.Format));
    }
    const UINT64 alignment = std::max(a.Alignment, b.Alignment);
    const UINT64 stride = (std::max(a.SizeInBytes, b.SizeInBytes) + alignment - 1) / alignment * alignment;

    D3D12_HEAP_DESC hd{};
    hd.SizeInBytes = stride * slots;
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
    for (std::size_t i = 0; i < slots; ++i) {
        Slot& s = slots_[i];
        HR(game->CreatePlacedResource(heapOnGame_.Get(), stride * i, &rd, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&s.onGame)));
        HR(output->CreatePlacedResource(heapOnOutput_.Get(), stride * i, &rd, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&s.onOutput)));
        s.send.create(game, D3D12_COMMAND_LIST_TYPE_COPY);
        s.receive.create(output, D3D12_COMMAND_LIST_TYPE_DIRECT);
    }
}

void ColorTransport::send(std::size_t slot, std::size_t buffer, std::uint64_t seq) {
    Slot& s = slots_[slot];
    s.send.begin();
    s.send.list->CopyResource(s.onGame.Get(), buffers_[buffer]);
    HR(copyQueue_->Wait(game_.drawn(), seq));
    s.send.submit(copyQueue_.Get());
    HR(copyQueue_->Signal(readyOnGame_.Get(), seq));
}

void ColorTransport::receive(std::size_t slot, std::uint64_t releaseValue) {
    Slot& s = slots_[slot];
    ID3D12Resource* const target = output_.backbuffer();
    s.receive.begin();
    const auto in = transition(target, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_DEST);
    s.receive.list->ResourceBarrier(1, &in);
    s.receive.list->CopyResource(target, s.onOutput.Get());
    const auto out = transition(target, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PRESENT);
    s.receive.list->ResourceBarrier(1, &out);
    s.receive.submit(output_.queue());
    HR(output_.queue()->Signal(released_.Get(), releaseValue));
}
