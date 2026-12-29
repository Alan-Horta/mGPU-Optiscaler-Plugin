#include "adapters/d3d12/gpu_work.h"

#include "common/handle.h"

UINT64 completed(ID3D12Fence* fence) {
    const UINT64 value = fence->GetCompletedValue();
    if (value == UINT64_MAX) throw HrError(DXGI_ERROR_DEVICE_REMOVED, "fence perdido: la GPU se reinició");
    return value;
}

void drainQueue(ID3D12Device* device, ID3D12CommandQueue* queue, const char* name) {
    ComPtr<ID3D12Fence> fence;
    HR(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)));
    HR(queue->Signal(fence.Get(), 1));
    const Handle done = makeEvent(true);
    HR(fence->SetEventOnCompletion(1, done.get()));
    if (WaitForSingleObject(done.get(), 5000) != WAIT_OBJECT_0) {
        throw HrError(DXGI_ERROR_DEVICE_HUNG, std::string("no terminó en 5 s: ") + name);
    }
}

D3D12_RESOURCE_BARRIER transition(ID3D12Resource* r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition = {r, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, from, to};
    return b;
}

void copyRegion(ID3D12GraphicsCommandList* list, ID3D12Resource* to, ID3D12Resource* from, const D3D12_BOX* box) {
    D3D12_TEXTURE_COPY_LOCATION target{to, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
    D3D12_TEXTURE_COPY_LOCATION source{from, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
    list->CopyTextureRegion(&target, 0, 0, 0, &source, box);
}

ComPtr<ID3D12Resource> createTexture(ID3D12Device* device, DXGI_FORMAT format, UINT width, UINT height, D3D12_RESOURCE_STATES state,
                                     D3D12_RESOURCE_FLAGS flags) {
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    rd.Width = width;
    rd.Height = height;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.Format = format;
    rd.SampleDesc.Count = 1;
    rd.Flags = flags;
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    ComPtr<ID3D12Resource> texture;
    HR(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &rd, state, nullptr, IID_PPV_ARGS(&texture)));
    return texture;
}

void Commands::create(ID3D12Device* device, D3D12_COMMAND_LIST_TYPE type) {
    HR(device->CreateCommandAllocator(type, IID_PPV_ARGS(&allocator)));
    HR(device->CreateCommandList(0, type, allocator.Get(), nullptr, IID_PPV_ARGS(&list)));
    HR(list->Close());
}

void Commands::begin() {
    HR(allocator->Reset());
    HR(list->Reset(allocator.Get(), nullptr));
}

void Commands::submit(ID3D12CommandQueue* queue) {
    HR(list->Close());
    ID3D12CommandList* lists[] = {list.Get()};
    queue->ExecuteCommandLists(1, lists);
}
