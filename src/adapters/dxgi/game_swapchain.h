// La swapchain que ve el juego: buffers en su GPU, salida por la otra.
//
// Dueños: el contexto de ffx y el juego la comparten por conteo de referencias. Ella es dueña
// de los buffers del juego, de la salida real y del recorrido entre las dos. shutdown() cierra
// la salida aunque alguien conserve una referencia, para poder crear otra en la misma ventana.
//
// Un buffer es del juego hasta su Present; desde ahí, de la copia, hasta que copied() llega a
// busyUntil. La cola del juego espera ese fence antes de volver a escribirlo.
#pragma once

#include "../../application/frame_pipeline.h"
#include "second_gpu_output.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

// Lo que el juego espera en GetFrameLatencyWaitableObject: un permiso por frame pendiente.
class LatencyCredits {
public:
    explicit LatencyCredits(UINT frames);
    void setLimit(UINT frames);
    // Nunca deja más permisos que el límite, aunque el juego no espere el objeto.
    void release(unsigned frames);
    void refill() { release(DXGI_MAX_SWAP_CHAIN_BUFFERS); }
    HANDLE duplicate() const;

private:
    Handle semaphore_;
    std::mutex mutex_;
    UINT limit_;
};

class GameSwapChain final : public IDXGISwapChain4 {
public:
    GameSwapChain(IDXGIFactory* factory, ID3D12CommandQueue* gameQueue, HWND window, const DXGI_SWAP_CHAIN_DESC1& desc,
                  const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fullscreen);
    void shutdown();

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override;
    ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(InterlockedIncrement(&refs_)); }
    ULONG STDMETHODCALLTYPE Release() override;

    HRESULT STDMETHODCALLTYPE GetDevice(REFIID id, void** out) override { return gameDevice_->QueryInterface(id, out); }
    HRESULT STDMETHODCALLTYPE GetBuffer(UINT i, REFIID id, void** out) override;
    UINT STDMETHODCALLTYPE GetCurrentBackBufferIndex() override { return index_; }
    HRESULT STDMETHODCALLTYPE Present(UINT sync, UINT flags) override { return show(sync, flags); }
    HRESULT STDMETHODCALLTYPE Present1(UINT sync, UINT flags, const DXGI_PRESENT_PARAMETERS*) override { return show(sync, flags); }
    HRESULT STDMETHODCALLTYPE ResizeBuffers(UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT flags) override;
    HRESULT STDMETHODCALLTYPE ResizeBuffers1(UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT flags, const UINT*, IUnknown* const*) override {
        return ResizeBuffers(n, w, h, f, flags);
    }
    HRESULT STDMETHODCALLTYPE GetDesc(DXGI_SWAP_CHAIN_DESC* d) override;
    HRESULT STDMETHODCALLTYPE GetDesc1(DXGI_SWAP_CHAIN_DESC1* d) override;
    HRESULT STDMETHODCALLTYPE SetFullscreenState(BOOL on, IDXGIOutput* o) override;
    HRESULT STDMETHODCALLTYPE ResizeTarget(const DXGI_MODE_DESC* d) override;
    HRESULT STDMETHODCALLTYPE GetLastPresentCount(UINT* n) override;
    HRESULT STDMETHODCALLTYPE SetMaximumFrameLatency(UINT n) override;
    HRESULT STDMETHODCALLTYPE GetMaximumFrameLatency(UINT* n) override;
    HANDLE STDMETHODCALLTYPE GetFrameLatencyWaitableObject() override;

    // Estas pasan igual a la swapchain real.
    HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID g, UINT n, const void* d) override { return forward([&](auto* s) { return s->SetPrivateData(g, n, d); }); }
    HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID g, const IUnknown* u) override { return forward([&](auto* s) { return s->SetPrivateDataInterface(g, u); }); }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID g, UINT* n, void* d) override { return forward([&](auto* s) { return s->GetPrivateData(g, n, d); }); }
    HRESULT STDMETHODCALLTYPE GetParent(REFIID id, void** out) override { return forward([&](auto* s) { return s->GetParent(id, out); }); }
    HRESULT STDMETHODCALLTYPE GetFullscreenState(BOOL* on, IDXGIOutput** o) override { return forward([&](auto* s) { return s->GetFullscreenState(on, o); }); }
    HRESULT STDMETHODCALLTYPE GetContainingOutput(IDXGIOutput** o) override { return forward([&](auto* s) { return s->GetContainingOutput(o); }); }
    HRESULT STDMETHODCALLTYPE GetFrameStatistics(DXGI_FRAME_STATISTICS* t) override { return forward([&](auto* s) { return s->GetFrameStatistics(t); }); }
    HRESULT STDMETHODCALLTYPE GetFullscreenDesc(DXGI_SWAP_CHAIN_FULLSCREEN_DESC* d) override { return forward([&](auto* s) { return s->GetFullscreenDesc(d); }); }
    HRESULT STDMETHODCALLTYPE GetHwnd(HWND* w) override { return forward([&](auto* s) { return s->GetHwnd(w); }); }
    HRESULT STDMETHODCALLTYPE GetCoreWindow(REFIID id, void** out) override { return forward([&](auto* s) { return s->GetCoreWindow(id, out); }); }
    BOOL STDMETHODCALLTYPE IsTemporaryMonoSupported() override { return FALSE; }
    HRESULT STDMETHODCALLTYPE GetRestrictToOutput(IDXGIOutput** o) override { return forward([&](auto* s) { return s->GetRestrictToOutput(o); }); }
    HRESULT STDMETHODCALLTYPE SetBackgroundColor(const DXGI_RGBA* c) override { return forward([&](auto* s) { return s->SetBackgroundColor(c); }); }
    HRESULT STDMETHODCALLTYPE GetBackgroundColor(DXGI_RGBA* c) override { return forward([&](auto* s) { return s->GetBackgroundColor(c); }); }
    HRESULT STDMETHODCALLTYPE SetRotation(DXGI_MODE_ROTATION r) override { return forward([&](auto* s) { return s->SetRotation(r); }); }
    HRESULT STDMETHODCALLTYPE GetRotation(DXGI_MODE_ROTATION* r) override { return forward([&](auto* s) { return s->GetRotation(r); }); }
    HRESULT STDMETHODCALLTYPE SetSourceSize(UINT w, UINT h) override { return forward([&](auto* s) { return s->SetSourceSize(w, h); }); }
    HRESULT STDMETHODCALLTYPE GetSourceSize(UINT* w, UINT* h) override { return forward([&](auto* s) { return s->GetSourceSize(w, h); }); }
    HRESULT STDMETHODCALLTYPE SetMatrixTransform(const DXGI_MATRIX_3X2_F* m) override { return forward([&](auto* s) { return s->SetMatrixTransform(m); }); }
    HRESULT STDMETHODCALLTYPE GetMatrixTransform(DXGI_MATRIX_3X2_F* m) override { return forward([&](auto* s) { return s->GetMatrixTransform(m); }); }
    HRESULT STDMETHODCALLTYPE CheckColorSpaceSupport(DXGI_COLOR_SPACE_TYPE c, UINT* n) override { return forward([&](auto* s) { return s->CheckColorSpaceSupport(c, n); }); }
    HRESULT STDMETHODCALLTYPE SetColorSpace1(DXGI_COLOR_SPACE_TYPE c) override;
    HRESULT STDMETHODCALLTYPE SetHDRMetaData(DXGI_HDR_METADATA_TYPE t, UINT n, void* d) override { return forward([&](auto* s) { return s->SetHDRMetaData(t, n, d); }); }

private:
    struct Buffer {
        ComPtr<ID3D12Resource> image;
        UINT64 busyUntil = 0;
    };
    ~GameSwapChain();

    template <class F>
    HRESULT forward(F&& call) {
        ComPtr<IDXGISwapChain4> real;
        {
            std::lock_guard lock(realMutex_);
            real = real_;
        }
        return real ? call(real.Get()) : DXGI_ERROR_INVALID_CALL;
    }
    HRESULT show(UINT sync, UINT flags);
    void waitDrawn(UINT64 seq);
    template <class F>
    HRESULT changeMode(const char* name, F&& call);
    void build();
    ComPtr<ID3D12Resource> createBuffer(const D3D12_RESOURCE_DESC& desc);

    LONG refs_ = 1;
    const ComPtr<ID3D12CommandQueue> gameQueue_;
    ComPtr<ID3D12Device> gameDevice_;
    ComPtr<ID3D12Fence> drawn_;  // lo señala la cola del juego en cada Present, con el número de frame
    const Handle drawnEvent_ = makeEvent(false);

    std::recursive_mutex mutex_;  // Present, cambios de tamaño y cierre no se cruzan
    DXGI_SWAP_CHAIN_DESC1 desc_;  // como lo pidió el juego
    std::vector<Buffer> buffers_;
    std::atomic<UINT> index_ = 0;
    UINT64 frame_ = 0;
    UINT64 lastSent_ = 0;  // último que aceptó el recorrido actual
    unsigned modeChanges_ = 0;  // en curso: mientras, no se presenta
    std::atomic<UINT> maxLatency_;
    LatencyCredits credits_;
    std::unique_ptr<SecondGpuOutput> output_;
    std::unique_ptr<FramePipeline> pipeline_;  // se destruye antes que output_

    std::mutex realMutex_;
    ComPtr<IDXGISwapChain4> real_;  // la misma de output_, para las llamadas que pasan directo
};
