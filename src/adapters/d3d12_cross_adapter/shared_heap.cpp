#include "adapters/d3d12_cross_adapter/shared_heap.h"

#include "common/handle.h"
#include "common/log.h"

namespace {

constexpr UINT64 kAddressAlignment = 64 * 1024;  // la que da VirtualAlloc

ComPtr<ID3D12Heap> openAt(ID3D12Device* device, const void* memory) {
    D3D12_FEATURE_DATA_EXISTING_HEAPS support{};
    ComPtr<ID3D12Device3> device3;
    ComPtr<ID3D12Heap> heap;
    if (SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_EXISTING_HEAPS, &support, sizeof(support))) && support.Supported &&
        SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&device3)))) {
        device3->OpenExistingHeapFromAddress(memory, IID_PPV_ARGS(&heap));  // si falla queda vacío
    }
    return heap;
}

}  // namespace

SharedHeap::SharedHeap(ID3D12Device* game, ID3D12Device* output, UINT64 bytes, UINT64 alignment) {
    if (openByAddress(game, output, bytes, alignment)) return;
    logLine("AVISO: un driver no abre memoria por dirección; el cruce le cuesta un poco más a la GPU del juego");
    D3D12_HEAP_DESC hd{};
    hd.SizeInBytes = bytes;
    hd.Properties.Type = D3D12_HEAP_TYPE_DEFAULT;
    hd.Alignment = alignment;
    hd.Flags = D3D12_HEAP_FLAG_SHARED | D3D12_HEAP_FLAG_SHARED_CROSS_ADAPTER;  // con ALLOW_ONLY_BUFFERS, CreateHeap da E_INVALIDARG
    HR(game->CreateHeap(&hd, IID_PPV_ARGS(&onGame_)));
    openOnOther(game, onGame_.Get(), output, IID_PPV_ARGS(&onOutput_));
}

bool SharedHeap::openByAddress(ID3D12Device* game, ID3D12Device* output, UINT64 bytes, UINT64 alignment) {
    if (alignment > kAddressAlignment) return false;
    memory_.reset(VirtualAlloc(nullptr, bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!memory_) return false;
    onGame_ = openAt(game, memory_.get());
    onOutput_ = openAt(output, memory_.get());
    if (onGame_ && onOutput_) return true;
    onGame_.Reset();
    onOutput_.Reset();
    memory_.reset();
    return false;
}

void openOnOther(ID3D12Device* owner, ID3D12DeviceChild* object, ID3D12Device* other, REFIID id, void** opened) {
    HANDLE raw = nullptr;
    HR(owner->CreateSharedHandle(object, nullptr, GENERIC_ALL, nullptr, &raw));
    const Handle handle(raw);
    HR(other->OpenSharedHandle(raw, id, opened));
}
