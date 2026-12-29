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
