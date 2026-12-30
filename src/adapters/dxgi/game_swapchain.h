// La swapchain que ve un juego de DXGI: traduce lo que pide a GameOutput.
//
// Dueños: la comparte el juego por conteo de referencias, y GameOutput, con el contexto de ffx. Ella es dueña de los
// buffers del juego. Si se destruye, cierra la salida: usa esos buffers.
#pragma once

#include "adapters/dxgi/game_buffers.h"
#include "adapters/dxgi/game_output.h"
#include "adapters/dxgi/latency_credits.h"

#include <atomic>
#include <memory>

class GameSwapChain final : public IDXGISwapChain4 {
public:
    // desc: como la pidió el juego.
    GameSwapChain(std::shared_ptr<GameOutput> output, const DXGI_SWAP_CHAIN_DESC1& desc);
    const std::shared_ptr<GameOutput>& output() const { return output_; }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override;
    ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(InterlockedIncrement(&refs_)); }
    ULONG STDMETHODCALLTYPE Release() override;

    HRESULT STDMETHODCALLTYPE GetDevice(REFIID id, void** out) override { return output_->gameDevice()->QueryInterface(id, out); }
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
    ~GameSwapChain() { output_->shutdown(); }

    template <class F>
    HRESULT forward(F&& call) { return output_->forward(std::forward<F>(call)); }
    HRESULT show(UINT sync, UINT flags);
    HRESULT showPaced(UINT sync, UINT flags);
    void build();

    LONG refs_ = 1;
    const std::shared_ptr<GameOutput> output_;
    // Lo de aquí abajo, con output_->lock()
    DXGI_SWAP_CHAIN_DESC1 desc_;
    GameBuffers buffers_;
    std::atomic<UINT> maxLatency_;
    LatencyCredits credits_;
};
