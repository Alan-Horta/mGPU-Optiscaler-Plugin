// Proveedor ffx_fg de prueba. Entrega al juego una swapchain falsa con buffers en su GPU y
// presenta un color desde la otra, para ver cómo reacciona OptiScaler. No cruza imágenes.
//
// Dueños: el contexto y el juego comparten la swapchain falsa por conteo de referencias. Ella
// es dueña de la real, su cola y sus buffers; espera a la GPU auxiliar antes de soltarlos.

#include "comun.h"

#include <ffx_api.h>
#include <ffx_framegeneration.h>
#include <dx12/ffx_api_dx12.h>

#include <memory>
#include <vector>

namespace {

class SplitSwapChain final : public IDXGISwapChain4 {
public:
    SplitSwapChain(IDXGIFactory* factory, ID3D12CommandQueue* gameQueue, HWND window, const DXGI_SWAP_CHAIN_DESC1& desc)
        : gameQueue_(gameQueue) {
        HR(gameQueue->GetDevice(IID_PPV_ARGS(&gameDevice_)));
        ComPtr<IDXGIFactory4> f;
        HR(factory->QueryInterface(IID_PPV_ARGS(&f)));
        const LUID game = gameDevice_->GetAdapterLuid();
        ComPtr<IDXGIAdapter1> adapter;
        for (UINT i = 0; f->EnumAdapters1(i, &adapter) == S_OK; ++i) {
            DXGI_ADAPTER_DESC1 d{};
            HR(adapter->GetDesc1(&d));
            const bool same = d.AdapterLuid.LowPart == game.LowPart && d.AdapterLuid.HighPart == game.HighPart;
            if (!same && !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) &&
                SUCCEEDED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device_)))) {
                break;
            }
        }
        if (!device_) throw std::runtime_error("no hay segunda GPU");
        D3D12_COMMAND_QUEUE_DESC qd{};
        HR(device_->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue_)));
        painter_.create(device_.Get(), queue_.Get());
        ComPtr<IDXGISwapChain1> sc;
        HR(f->CreateSwapChainForHwnd(queue_.Get(), window, &desc, nullptr, nullptr, &sc));
        HR(sc.As(&real_));
        createBuffers();
    }

    // IUnknown
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (id != __uuidof(IUnknown) && id != __uuidof(IDXGIObject) && id != __uuidof(IDXGIDeviceSubObject) &&
            id != __uuidof(IDXGISwapChain) && id != __uuidof(IDXGISwapChain1) && id != __uuidof(IDXGISwapChain2) &&
            id != __uuidof(IDXGISwapChain3) && id != __uuidof(IDXGISwapChain4)) {
            return E_NOINTERFACE;
        }
        *out = static_cast<IDXGISwapChain4*>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(InterlockedIncrement(&refs_)); }
    ULONG STDMETHODCALLTYPE Release() override {
        const LONG left = InterlockedDecrement(&refs_);
        if (!left) delete this;
        return static_cast<ULONG>(left);
    }

    // Lo que cambia: el juego ve su GPU y sus buffers; Present sale por la otra.
    HRESULT STDMETHODCALLTYPE GetDevice(REFIID id, void** out) override { return gameDevice_->QueryInterface(id, out); }
    HRESULT STDMETHODCALLTYPE GetBuffer(UINT i, REFIID id, void** out) override {
        return i < buffers_.size() ? buffers_[i]->QueryInterface(id, out) : DXGI_ERROR_INVALID_CALL;
    }
    HRESULT STDMETHODCALLTYPE Present(UINT sync, UINT flags) override { return show(sync, flags); }
    HRESULT STDMETHODCALLTYPE Present1(UINT sync, UINT flags, const DXGI_PRESENT_PARAMETERS*) override { return show(sync, flags); }
    HRESULT STDMETHODCALLTYPE ResizeBuffers(UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT flags) override {
        painter_.wait();
        buffers_.clear();
        const HRESULT hr = real_->ResizeBuffers(n, w, h, f, flags);
        return guarded([&] { createBuffers(); }, hr);
    }
    HRESULT STDMETHODCALLTYPE ResizeBuffers1(UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT flags, const UINT*, IUnknown* const*) override {
        return ResizeBuffers(n, w, h, f, flags);
    }

    // El resto pasa igual a la swapchain real.
    HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID g, UINT n, const void* d) override { return real_->SetPrivateData(g, n, d); }
    HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID g, const IUnknown* u) override { return real_->SetPrivateDataInterface(g, u); }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID g, UINT* n, void* d) override { return real_->GetPrivateData(g, n, d); }
    HRESULT STDMETHODCALLTYPE GetParent(REFIID id, void** out) override { return real_->GetParent(id, out); }
    HRESULT STDMETHODCALLTYPE SetFullscreenState(BOOL on, IDXGIOutput* o) override { return real_->SetFullscreenState(on, o); }
    HRESULT STDMETHODCALLTYPE GetFullscreenState(BOOL* on, IDXGIOutput** o) override { return real_->GetFullscreenState(on, o); }
    HRESULT STDMETHODCALLTYPE GetDesc(DXGI_SWAP_CHAIN_DESC* d) override { return real_->GetDesc(d); }
    HRESULT STDMETHODCALLTYPE ResizeTarget(const DXGI_MODE_DESC* d) override { return real_->ResizeTarget(d); }
    HRESULT STDMETHODCALLTYPE GetContainingOutput(IDXGIOutput** o) override { return real_->GetContainingOutput(o); }
    HRESULT STDMETHODCALLTYPE GetFrameStatistics(DXGI_FRAME_STATISTICS* s) override { return real_->GetFrameStatistics(s); }
    HRESULT STDMETHODCALLTYPE GetLastPresentCount(UINT* n) override { return real_->GetLastPresentCount(n); }
    HRESULT STDMETHODCALLTYPE GetDesc1(DXGI_SWAP_CHAIN_DESC1* d) override { return real_->GetDesc1(d); }
    HRESULT STDMETHODCALLTYPE GetFullscreenDesc(DXGI_SWAP_CHAIN_FULLSCREEN_DESC* d) override { return real_->GetFullscreenDesc(d); }
    HRESULT STDMETHODCALLTYPE GetHwnd(HWND* w) override { return real_->GetHwnd(w); }
    HRESULT STDMETHODCALLTYPE GetCoreWindow(REFIID id, void** out) override { return real_->GetCoreWindow(id, out); }
    BOOL STDMETHODCALLTYPE IsTemporaryMonoSupported() override { return real_->IsTemporaryMonoSupported(); }
    HRESULT STDMETHODCALLTYPE GetRestrictToOutput(IDXGIOutput** o) override { return real_->GetRestrictToOutput(o); }
    HRESULT STDMETHODCALLTYPE SetBackgroundColor(const DXGI_RGBA* c) override { return real_->SetBackgroundColor(c); }
    HRESULT STDMETHODCALLTYPE GetBackgroundColor(DXGI_RGBA* c) override { return real_->GetBackgroundColor(c); }
    HRESULT STDMETHODCALLTYPE SetRotation(DXGI_MODE_ROTATION r) override { return real_->SetRotation(r); }
    HRESULT STDMETHODCALLTYPE GetRotation(DXGI_MODE_ROTATION* r) override { return real_->GetRotation(r); }
    HRESULT STDMETHODCALLTYPE SetSourceSize(UINT w, UINT h) override { return real_->SetSourceSize(w, h); }
    HRESULT STDMETHODCALLTYPE GetSourceSize(UINT* w, UINT* h) override { return real_->GetSourceSize(w, h); }
    HRESULT STDMETHODCALLTYPE SetMaximumFrameLatency(UINT n) override { return real_->SetMaximumFrameLatency(n); }
    HRESULT STDMETHODCALLTYPE GetMaximumFrameLatency(UINT* n) override { return real_->GetMaximumFrameLatency(n); }
    HANDLE STDMETHODCALLTYPE GetFrameLatencyWaitableObject() override { return real_->GetFrameLatencyWaitableObject(); }
    HRESULT STDMETHODCALLTYPE SetMatrixTransform(const DXGI_MATRIX_3X2_F* m) override { return real_->SetMatrixTransform(m); }
    HRESULT STDMETHODCALLTYPE GetMatrixTransform(DXGI_MATRIX_3X2_F* m) override { return real_->GetMatrixTransform(m); }
    UINT STDMETHODCALLTYPE GetCurrentBackBufferIndex() override { return real_->GetCurrentBackBufferIndex(); }
    HRESULT STDMETHODCALLTYPE CheckColorSpaceSupport(DXGI_COLOR_SPACE_TYPE c, UINT* s) override { return real_->CheckColorSpaceSupport(c, s); }
    HRESULT STDMETHODCALLTYPE SetColorSpace1(DXGI_COLOR_SPACE_TYPE c) override { return real_->SetColorSpace1(c); }
    HRESULT STDMETHODCALLTYPE SetHDRMetaData(DXGI_HDR_METADATA_TYPE t, UINT n, void* d) override { return real_->SetHDRMetaData(t, n, d); }

private:
    ~SplitSwapChain() {
        guarded([&] { painter_.wait(); }, S_OK);
        reportErrors(device_.Get(), "GPU que presenta");
    }
    template <class F>
    static HRESULT guarded(F&& body, HRESULT previous) {
        if (FAILED(previous)) return previous;
        try {
            body();
            return S_OK;
        } catch (const std::exception& e) {
            std::printf("proveedor: %s\n", e.what());
            return E_FAIL;
        }
    }
    void createBuffers() {
        DXGI_SWAP_CHAIN_DESC1 d{};
        HR(real_->GetDesc1(&d));
        D3D12_HEAP_PROPERTIES hp{};
        hp.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC rd{};
        rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        rd.Width = d.Width;
        rd.Height = d.Height;
        rd.DepthOrArraySize = 1;
        rd.MipLevels = 1;
        rd.Format = d.Format;
        rd.SampleDesc.Count = 1;
        rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        buffers_.resize(d.BufferCount);
        for (auto& b : buffers_) {
            HR(gameDevice_->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_PRESENT, nullptr,
                                                    IID_PPV_ARGS(&b)));
        }
    }
    HRESULT show(UINT sync, UINT flags) {
        if (flags & DXGI_PRESENT_TEST) return real_->Present(sync, flags);
        const HRESULT hr = guarded([&] {
            ComPtr<ID3D12Resource> target;
            HR(real_->GetBuffer(real_->GetCurrentBackBufferIndex(), IID_PPV_ARGS(&target)));
            const float level = static_cast<float>(frame_++ % 240) / 480.0f;
            painter_.clear(target.Get(), {0.0f, level, 0.3f, 1.0f});
        }, S_OK);
        // OptiScaler conserva la swapchain hasta cerrar: el destructor puede no correr.
        if (frame_ % 300 == 0) reportErrors(device_.Get(), "GPU que presenta");
        return FAILED(hr) ? hr : real_->Present(sync, flags);
    }

    LONG refs_ = 1;
    UINT64 frame_ = 0;
    ComPtr<ID3D12CommandQueue> gameQueue_;
    ComPtr<ID3D12Device> gameDevice_, device_;
    std::vector<ComPtr<ID3D12Resource>> buffers_;
    ComPtr<ID3D12CommandQueue> queue_;
    Painter painter_;
    ComPtr<IDXGISwapChain4> real_;
};

struct Context {
    ComPtr<IDXGISwapChain4> swapchain;  // vacío en el contexto de generación
};

ffxReturnCode_t createSwapChain(ffxContext* out, IDXGIFactory* factory, ID3D12CommandQueue* queue, HWND window,
                                const DXGI_SWAP_CHAIN_DESC1& desc, IDXGISwapChain4** swapchain) {
    try {
        auto context = std::make_unique<Context>();
        context->swapchain.Attach(new SplitSwapChain(factory, queue, window, desc));
        context->swapchain.CopyTo(swapchain);
        *out = context.release();
        return FFX_API_RETURN_OK;
    } catch (const std::exception& e) {
        std::printf("proveedor: %s\n", e.what());
        return FFX_API_RETURN_ERROR_RUNTIME_ERROR;
    }
}

}  // namespace

extern "C" {

__declspec(dllexport) ffxReturnCode_t ffxCreateContext(ffxContext* context, ffxCreateContextDescHeader* desc, const ffxAllocationCallbacks*) {
    if (!context || !desc) return FFX_API_RETURN_ERROR_PARAMETER;
    if (desc->type == FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATIONSWAPCHAIN_FOR_HWND_DX12) {
        const auto* d = reinterpret_cast<const ffxCreateContextDescFrameGenerationSwapChainForHwndDX12*>(desc);
        return createSwapChain(context, d->dxgiFactory, d->gameQueue, d->hwnd, *d->desc, d->swapchain);
    }
    if (desc->type == FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATIONSWAPCHAIN_NEW_DX12) {
        const auto* d = reinterpret_cast<const ffxCreateContextDescFrameGenerationSwapChainNewDX12*>(desc);
        DXGI_SWAP_CHAIN_DESC1 one{};
        one.Width = d->desc->BufferDesc.Width;
        one.Height = d->desc->BufferDesc.Height;
        one.Format = d->desc->BufferDesc.Format;
        one.SampleDesc = d->desc->SampleDesc;
        one.BufferUsage = d->desc->BufferUsage;
        one.BufferCount = d->desc->BufferCount;
        one.SwapEffect = d->desc->SwapEffect;
        one.Flags = d->desc->Flags;
        return createSwapChain(context, d->dxgiFactory, d->gameQueue, d->desc->OutputWindow, one, d->swapchain);
    }
    if (desc->type == FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION) {
        *context = new Context;
        return FFX_API_RETURN_OK;
    }
    return FFX_API_RETURN_ERROR_UNKNOWN_DESCTYPE;
}

__declspec(dllexport) ffxReturnCode_t ffxDestroyContext(ffxContext* context, const ffxAllocationCallbacks*) {
    if (!context) return FFX_API_RETURN_ERROR_PARAMETER;
    delete static_cast<Context*>(*context);
    *context = nullptr;
    return FFX_API_RETURN_OK;
}

__declspec(dllexport) ffxReturnCode_t ffxConfigure(ffxContext*, const ffxConfigureDescHeader*) { return FFX_API_RETURN_OK; }
__declspec(dllexport) ffxReturnCode_t ffxDispatch(ffxContext*, const ffxDispatchDescHeader*) { return FFX_API_RETURN_OK; }

__declspec(dllexport) ffxReturnCode_t ffxQuery(ffxContext*, ffxQueryDescHeader* desc) {
    if (!desc || desc->type != FFX_API_QUERY_DESC_TYPE_GET_VERSIONS) return FFX_API_RETURN_ERROR_UNKNOWN_DESCTYPE;
    auto* q = reinterpret_cast<ffxQueryDescGetVersions*>(desc);
    if (q->versionIds && q->versionNames && *q->outputCount) {
        q->versionIds[0] = 1;
        q->versionNames[0] = "0.0.1";
    }
    *q->outputCount = 1;
    return FFX_API_RETURN_OK;
}

}  // extern "C"
