#pragma once

#include <windows.h>

#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <cstdio>
#include <stdexcept>
#include <string>

using Microsoft::WRL::ComPtr;

inline void check(HRESULT hr, const char* what) {
    if (SUCCEEDED(hr)) return;
    char code[16];
    std::snprintf(code, sizeof(code), "0x%08lX", static_cast<unsigned long>(hr));
    throw std::runtime_error(std::string(what) + " -> " + code);
}
#define HR(expression) check((expression), #expression)

// Errores que la capa de depuración guardó para esta GPU; 0 si la capa no está activa.
// Dice qué hilo provocó cada error, con su pila (módulo+desplazamiento): el aviso llega en ese mismo hilo.
inline void traceErrors(ID3D12Device* device) {
    ComPtr<ID3D12InfoQueue1> info;
    if (!device || FAILED(device->QueryInterface(IID_PPV_ARGS(&info)))) return;
    const auto onMessage = [](D3D12_MESSAGE_CATEGORY, D3D12_MESSAGE_SEVERITY severity, D3D12_MESSAGE_ID, LPCSTR text, void*) {
        if (severity > D3D12_MESSAGE_SEVERITY_ERROR) return;
        void* stack[40];
        const USHORT count = CaptureStackBackTrace(1, 40, stack, nullptr);
        std::string line = "pila de: " + std::string(text).substr(0, 80);
        for (USHORT i = 0; i < count; ++i) {
            HMODULE module = nullptr;
            char path[MAX_PATH] = "?";
            if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCSTR>(stack[i]), &module)) GetModuleFileNameA(module, path, MAX_PATH);
            const char* name = strrchr(path, '\\');
            char at[MAX_PATH + 32];
            snprintf(at, sizeof(at), "\n    %s+0x%llx", name ? name + 1 : path, static_cast<unsigned long long>(static_cast<char*>(stack[i]) - reinterpret_cast<char*>(module)));
            line += at;
        }
        std::printf("%s\n", line.c_str());
    };
    DWORD cookie = 0;
    info->RegisterMessageCallback(onMessage, D3D12_MESSAGE_CALLBACK_FLAG_NONE, nullptr, &cookie);
}

inline size_t reportErrors(ID3D12Device* device, const char* who) {
    ComPtr<ID3D12InfoQueue> info;
    if (!device || FAILED(device->QueryInterface(IID_PPV_ARGS(&info)))) return 0;
    size_t bad = 0;
    for (UINT64 i = 0; i < info->GetNumStoredMessages(); ++i) {
        SIZE_T size = 0;
        info->GetMessage(i, nullptr, &size);
        std::string bytes(size, '\0');
        auto* m = reinterpret_cast<D3D12_MESSAGE*>(bytes.data());
        if (FAILED(info->GetMessage(i, m, &size)) || m->Severity > D3D12_MESSAGE_SEVERITY_ERROR) continue;
        ++bad;
        std::printf("%s: %s\n", who, m->pDescription);
    }
    std::printf("%s: capa de depuración activa, %zu errores\n", who, bad);
    info->ClearStoredMessages();
    return bad;
}

inline D3D12_RESOURCE_BARRIER transition(ID3D12Resource* r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition = {r, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, from, to};
    return b;
}

// Limpia una imagen con un color y espera a que termine: aquí no se mide nada.
class Painter {
public:
    void create(ID3D12Device* device, ID3D12CommandQueue* queue) {
        device_ = device;
        queue_ = queue;
        HR(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator_)));
        HR(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator_.Get(), nullptr, IID_PPV_ARGS(&list_)));
        HR(list_->Close());
        HR(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_)));
        D3D12_DESCRIPTOR_HEAP_DESC hd{};
        hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        hd.NumDescriptors = 1;
        HR(device->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heap_)));
    }
    void clear(ID3D12Resource* target, const float (&color)[4]) {
        const auto rtv = heap_->GetCPUDescriptorHandleForHeapStart();
        device_->CreateRenderTargetView(target, nullptr, rtv);
        HR(allocator_->Reset());
        HR(list_->Reset(allocator_.Get(), nullptr));
        const auto in = transition(target, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
        list_->ResourceBarrier(1, &in);
        list_->ClearRenderTargetView(rtv, color, 0, nullptr);
        const auto out = transition(target, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
        list_->ResourceBarrier(1, &out);
        HR(list_->Close());
        ID3D12CommandList* lists[] = {list_.Get()};
        queue_->ExecuteCommandLists(1, lists);
        wait();
    }
    // Todo lo enviado antes a la cola terminó al volver.
    void wait() {
        if (!queue_) return;
        HR(queue_->Signal(fence_.Get(), ++value_));
        HR(fence_->SetEventOnCompletion(value_, nullptr));
    }

private:
    ComPtr<ID3D12Device> device_;
    ComPtr<ID3D12CommandQueue> queue_;
    ComPtr<ID3D12CommandAllocator> allocator_;
    ComPtr<ID3D12GraphicsCommandList> list_;
    ComPtr<ID3D12Fence> fence_;
    ComPtr<ID3D12DescriptorHeap> heap_;
    UINT64 value_ = 0;
};
