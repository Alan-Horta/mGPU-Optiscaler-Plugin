// La swapchain que ve el juego: traduce lo que pide DXGI al recorrido de los frames.
//
// Dueños: el contexto de ffx y el juego la comparten por conteo de referencias. Ella es dueña
// de los buffers del juego, de las copias de sus datos, de la salida real y del recorrido entre las dos. shutdown() cierra
// la salida aunque alguien conserve una referencia, para poder crear otra en la misma ventana.
#pragma once

#include "adapters/d3d12/game_inputs.h"
#include "adapters/d3d12/game_queue.h"
#include "adapters/dxgi/game_buffers.h"
#include "adapters/dxgi/latency_credits.h"
#include "adapters/dxgi/second_gpu_output.h"
#include "application/frame_pipeline.h"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>

// Arma el recorrido para los buffers actuales. Lo decide quien arma el plugin, no la swapchain.
using PipelineFactory = std::function<std::unique_ptr<FramePipeline>(GameQueue& game, const GameBuffers& buffers, const GameInputs& inputs,
                                                                     SecondGpuOutput& output, std::function<void(unsigned)> onConsumed)>;

class GameSwapChain final : public IDXGISwapChain4 {
public:
    GameSwapChain(std::unique_ptr<GameQueue> game, std::unique_ptr<SecondGpuOutput> output, const DXGI_SWAP_CHAIN_DESC1& desc,
                  PipelineFactory makePipeline);
    void shutdown();
    // Graba en la lista del juego la copia de los datos del frame que sigue. El juego la envía a su
    // cola antes del Present de ese frame. Entre las dos cosas nadie puede cambiar el tamaño ni cerrar:
    // OptiScaler lo asegura con su propio mutex (UseMutexForSwapchain, encendido por defecto).
    void captureInputs(const InputTextures& textures);

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override;
    ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(InterlockedIncrement(&refs_)); }
    ULONG STDMETHODCALLTYPE Release() override;

    HRESULT STDMETHODCALLTYPE GetDevice(REFIID id, void** out) override { return game_->device()->QueryInterface(id, out); }
    HRESULT STDMETHODCALLTYPE GetBuffer(UINT i, REFIID id, void** out) override;
    UINT STDMETHODCALLTYPE GetCurrentBackBufferIndex() override { return buffers_.current(); }
    HRESULT STDMETHODCALLTYPE Present(UINT sync, UINT flags) override { return showPaced(sync, flags); }
    HRESULT STDMETHODCALLTYPE Present1(UINT sync, UINT flags, const DXGI_PRESENT_PARAMETERS*) override { return showPaced(sync, flags); }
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
    // Además detiene al juego si la salida va más lenta. Fuera del mutex: otro hilo puede cerrar o cambiar el tamaño.
    HRESULT showPaced(UINT sync, UINT flags);
    template <class F>
    HRESULT changeMode(const char* name, F&& call);
    void build();
    void releaseInputs();

    LONG refs_ = 1;
    const std::unique_ptr<GameQueue> game_;
    const PipelineFactory makePipeline_;

    std::recursive_mutex mutex_;  // Present, cambios de tamaño y cierre no se cruzan
    DXGI_SWAP_CHAIN_DESC1 desc_;  // como lo pidió el juego
    GameBuffers buffers_;
    GameInputs inputs_;
    UINT64 frame_ = 0;
    const PreciseTimer timer_;
    double nextPresent_ = 0;                // solo el hilo que presenta del juego
    UINT64 lastSent_ = 0;  // último que aceptó el recorrido actual
    unsigned modeChanges_ = 0;  // en curso: mientras, no se presenta
    std::atomic<UINT> maxLatency_;
    LatencyCredits credits_;
    std::unique_ptr<SecondGpuOutput> output_;
    std::unique_ptr<FramePipeline> pipeline_;  // se destruye antes que output_ y que las imágenes

    std::mutex realMutex_;
    ComPtr<IDXGISwapChain4> real_;  // la misma de output_, para las llamadas que pasan directo
};
