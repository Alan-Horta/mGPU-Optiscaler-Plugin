#include "adapters/dxgi/discreet_queue.h"

#include <atomic>
#include <utility>

namespace {

constexpr std::size_t kGetDesc = 18;  // lugar de GetDesc en ID3D12CommandQueue (d3d12.h)

// Un método que devuelve una estructura recibe dónde escribirla como primer argumento.
using GetDesc = D3D12_COMMAND_QUEUE_DESC*(STDMETHODCALLTYPE*)(ID3D12CommandQueue*, D3D12_COMMAND_QUEUE_DESC*);
std::atomic<GetDesc> realGetDesc = nullptr;  // de D3D12: la misma para todas las colas

D3D12_COMMAND_QUEUE_DESC* STDMETHODCALLTYPE discreetDesc(ID3D12CommandQueue* queue, D3D12_COMMAND_QUEUE_DESC* out) {
    realGetDesc.load()(queue, out);
    out->Type = D3D12_COMMAND_LIST_TYPE_COMPUTE;
    return out;
}

void**& tableOf(ID3D12CommandQueue* queue) { return *reinterpret_cast<void***>(queue); }

bool isCode(const void* address) {
    MEMORY_BASIC_INFORMATION m{};
    constexpr DWORD kExecutable = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    return VirtualQuery(address, &m, sizeof(m)) != 0 && m.State == MEM_COMMIT && (m.Protect & kExecutable) != 0;
}

// D3D12 puede tener más métodos que el encabezado: se copian todos los que haya.
std::size_t methodsIn(void** table) {
    std::size_t count = 0;
    while (isCode(table[count])) ++count;
    return count;
}

// ReShade envuelve la cola, pero los parches de un overlay reciben la de dentro.
ComPtr<ID3D12CommandQueue> behindReShade(ComPtr<ID3D12CommandQueue> queue) {
    // IID_UnwrappedObject de ReShade 6.7 en adelante, como en OptiScaler (Util.cpp).
    constexpr GUID kUnwrapped = {0x7f2c9a11, 0x3b4e, 0x4d6a, {0x81, 0x2f, 0x5e, 0x9c, 0xd3, 0x7a, 0x1b, 0x42}};
    ComPtr<IUnknown> inside;
    ComPtr<ID3D12CommandQueue> real;
    if (SUCCEEDED(queue->QueryInterface(kUnwrapped, reinterpret_cast<void**>(inside.GetAddressOf()))) && inside && SUCCEEDED(inside.As(&real))) return real;
    return queue;
}

}  // namespace

DiscreetQueue::DiscreetQueue(ComPtr<ID3D12CommandQueue> queue) : queue_(behindReShade(std::move(queue))), original_(tableOf(queue_.Get())) {
    table_.assign(original_ - 1, original_ + methodsIn(original_));
    void*& getDesc = table_.at(1 + kGetDesc);
    realGetDesc = reinterpret_cast<GetDesc>(getDesc);
    getDesc = reinterpret_cast<void*>(&discreetDesc);
    tableOf(queue_.Get()) = table_.data() + 1;
}

DiscreetQueue::~DiscreetQueue() { tableOf(queue_.Get()) = original_; }
