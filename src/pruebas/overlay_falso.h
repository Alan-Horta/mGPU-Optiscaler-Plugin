// Hace del overlay de Rockstar (SocialClubD3D12Renderer.dll): se engancha con el juego ya presentando, toma por cola
// del juego la primera directa que ve trabajar y, en el siguiente Present, le manda trabajo hecho en la GPU del juego.
// Como el de verdad, olvida la cola cuando el juego cambia el tamaño.
#pragma once

#include "pruebas/comun.h"

#include <detours/detours.h>

#include <atomic>
#include <cstdio>
#include <stdexcept>

class FakeOverlay {
public:
    ~FakeOverlay() { attach(false); }

    // Con el juego quieto un momento, para que el primero en trabajar sea quien presenta: el peor caso.
    void install(ID3D12CommandQueue* any) {
        void** const table = *reinterpret_cast<void***>(any);
        execute_ = reinterpret_cast<Execute>(table[10]);
        signal_ = reinterpret_cast<Signal>(table[14]);
        attach(true);
        std::printf("overlay enganchado\n");
        Sleep(100);
    }
    void forget() { seen_ = tried_ = nullptr, screen_ = nullptr; }

    // El juego hizo otra salida.
    void follow(IDXGISwapChain* game) {
        gameScreen_ = game;
        forget();
    }

    // Más fiel, para juegos con Streamline: engancha también el Present de sus envolturas y se queda con la primera
    // salida que presenta. Si su GPU y la de la cola no son la misma, no arranca; reintenta en cada frame.
    void installOnPresent(ID3D12CommandQueue* any, IDXGISwapChain* game) {
        self_ = this;
        follow(game);
        present_ = reinterpret_cast<Present>((*reinterpret_cast<void***>(game))[8]);
        install(any);
    }

    // Lo que hace el de verdad en el Present del juego: una lista y un fence de la GPU del juego en la cola que vio.
    void onPresent(ID3D12Device* device, ID3D12CommandQueue* game) {
        ID3D12CommandQueue* const queue = seen_;
        if (!installed_ || !queue || queue == tried_) return;
        tried_ = queue;
        ++starts_;
        if (queue != game) ++wrong_;
        std::printf("overlay: tomó la cola %s\n", queue == game ? "del juego" : "de OTRA GPU");
        std::fflush(stdout);

        HR(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator_)));
        HR(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator_.Get(), nullptr, IID_PPV_ARGS(&list_)));
        HR(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_)));
        HR(list_->Close());
        ID3D12CommandList* lists[] = {list_.Get()};
        queue->ExecuteCommandLists(1, lists);
        const HRESULT hr = queue->Signal(fence_.Get(), 1);
        if (FAILED(hr)) {
            std::printf("overlay: no arrancó, Signal -> 0x%08lX\n", static_cast<unsigned long>(hr));
            return;
        }
        HR(fence_->SetEventOnCompletion(1, nullptr));
        ++started_;
    }
    // Falso si no arrancó todas las veces.
    bool print() const {
        std::printf("overlay: %u arranques, %u bien, %u con la cola equivocada\n", starts_, started_, wrong_);
        return starts_ > 0 && started_ == starts_;
    }

private:
    using Execute = void(STDMETHODCALLTYPE*)(ID3D12CommandQueue*, UINT, ID3D12CommandList* const*);
    using Signal = HRESULT(STDMETHODCALLTYPE*)(ID3D12CommandQueue*, ID3D12Fence*, UINT64);
    using Present = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
    static inline Present present_ = nullptr;
    static inline FakeOverlay* self_ = nullptr;
    static inline std::atomic<IDXGISwapChain*> screen_ = nullptr;
    static inline Execute execute_ = nullptr;
    static inline Signal signal_ = nullptr;
    static inline std::atomic<ID3D12CommandQueue*> seen_ = nullptr;

    static HRESULT STDMETHODCALLTYPE onScreen(IDXGISwapChain* screen, UINT sync, UINT flags) {
        IDXGISwapChain* none = nullptr;
        if (screen_.compare_exchange_strong(none, screen)) {
            std::printf("overlay: tomó la salida %s\n", screen == self_->gameScreen_ ? "del juego" : "de la SEGUNDA GPU");
            std::fflush(stdout);
        }
        if (screen_ == screen) self_->tryStart(screen);
        return present_(screen, sync, flags);
    }
    void tryStart(IDXGISwapChain* screen) {
        ID3D12CommandQueue* const queue = seen_;
        if (!queue || queue == tried_) return;
        ComPtr<ID3D12Device> device, owner;
        HR(screen->GetDevice(IID_PPV_ARGS(&device)));
        HR(queue->GetDevice(IID_PPV_ARGS(&owner)));
        const LUID a = device->GetAdapterLuid(), b = owner->GetAdapterLuid();
        if (a.LowPart == b.LowPart && a.HighPart == b.HighPart && screen == gameScreen_) {
            tried_ = queue;
            ++starts_, ++started_;
        } else if (!wrong_++) {
            ++starts_;
        }
    }
    static void see(ID3D12CommandQueue* queue) {
        ID3D12CommandQueue* none = nullptr;
        if (!seen_ && queue->GetDesc().Type == D3D12_COMMAND_LIST_TYPE_DIRECT) seen_.compare_exchange_strong(none, queue);
    }
    static void STDMETHODCALLTYPE onExecute(ID3D12CommandQueue* q, UINT n, ID3D12CommandList* const* lists) {
        see(q);
        execute_(q, n, lists);
    }
    static HRESULT STDMETHODCALLTYPE onSignal(ID3D12CommandQueue* q, ID3D12Fence* fence, UINT64 value) {
        see(q);
        return signal_(q, fence, value);
    }
    void attach(bool on) {
        if (on == installed_) return;
        const auto change = on ? &DetourAttach : &DetourDetach;
        DetourTransactionBegin();
        change(reinterpret_cast<void**>(&execute_), reinterpret_cast<void*>(&onExecute));
        change(reinterpret_cast<void**>(&signal_), reinterpret_cast<void*>(&onSignal));
        if (present_) change(reinterpret_cast<void**>(&present_), reinterpret_cast<void*>(&onScreen));
        if (DetourTransactionCommit() != NO_ERROR) throw std::runtime_error("no se pudo enganchar el overlay");
        installed_ = on;
    }

    bool installed_ = false;
    IDXGISwapChain* gameScreen_ = nullptr;
    ID3D12CommandQueue* tried_ = nullptr;
    unsigned starts_ = 0, started_ = 0, wrong_ = 0;
    ComPtr<ID3D12CommandAllocator> allocator_;
    ComPtr<ID3D12GraphicsCommandList> list_;
    ComPtr<ID3D12Fence> fence_;
};
