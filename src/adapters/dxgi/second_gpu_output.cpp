#include "second_gpu_output.h"

namespace {

// La GPU que tiene conectado el monitor donde está la ventana.
ComPtr<IDXGIAdapter1> adapterOf(HWND window, DXGI_ADAPTER_DESC1& found) {
    const HMONITOR monitor = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
    ComPtr<IDXGIFactory1> factory;  // propia: la del juego puede ser anterior a un cambio de monitores
    HR(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)));
    ComPtr<IDXGIAdapter1> adapter;
    for (UINT i = 0; factory->EnumAdapters1(i, &adapter) == S_OK; ++i) {
        HR(adapter->GetDesc1(&found));
        ComPtr<IDXGIOutput> output;
        for (UINT k = 0; adapter->EnumOutputs(k, &output) == S_OK; ++k) {
            DXGI_OUTPUT_DESC d{};
            HR(output->GetDesc(&d));
            if (d.Monitor == monitor) return adapter;
        }
    }
    throw HrError(DXGI_ERROR_NOT_FOUND, "ninguna GPU dice tener el monitor de la ventana");
}

}  // namespace

SecondGpuOutput::SecondGpuOutput(IDXGIFactory* factory, LUID gameGpu, HWND window, const DXGI_SWAP_CHAIN_DESC1& wanted,
                                 const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fullscreen) {
    DXGI_ADAPTER_DESC1 gpu{};
    const auto adapter = adapterOf(window, gpu);
    if (sameLuid(gpu.AdapterLuid, gameGpu)) {
        throw HrError(DXGI_ERROR_UNSUPPORTED, "el monitor está conectado a la misma GPU que usa el juego; tiene que estar en la otra");
    }
    HR(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device_)));
    D3D12_COMMAND_QUEUE_DESC qd{};
    qd.Priority = D3D12_COMMAND_QUEUE_PRIORITY_HIGH;
    HR(device_->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue_)));

    ComPtr<IDXGIFactory5> f;
    HR(factory->QueryInterface(IID_PPV_ARGS(&f)));
    BOOL allowed = FALSE;
    tearing_ = SUCCEEDED(f->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allowed, sizeof(allowed))) && allowed;

    DXGI_SWAP_CHAIN_DESC1 d = wanted;
    d.BufferCount = kBuffers;
    d.BufferUsage |= DXGI_USAGE_RENDER_TARGET_OUTPUT;
    d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    d.Flags = realFlags(wanted.Flags);
    ComPtr<IDXGISwapChain1> sc;
    HR(f->CreateSwapChainForHwnd(queue_.Get(), window, &d, fullscreen, nullptr, &sc));
    HR(sc.As(&swapchain_));
    HR(swapchain_->SetMaximumFrameLatency(1));
    turn_ = Handle(swapchain_->GetFrameLatencyWaitableObject());
    if (!turn_) throw HrError(E_FAIL, "la swapchain no dio objeto de espera");
    fetchBackbuffers();
    logLine("presenta: %ls, tearing %s", gpu.Description, tearing_ ? "permitido" : "no disponible");
}

// Espera y tearing no se pueden poner ni quitar después de crear la swapchain: van siempre.
UINT SecondGpuOutput::realFlags(UINT gameFlags) const {
    return (gameFlags & DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH) | DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT |
           (tearing_ ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0u);
}

void SecondGpuOutput::fetchBackbuffers() {
    backbuffers_.resize(kBuffers);
    for (UINT i = 0; i < kBuffers; ++i) HR(swapchain_->GetBuffer(i, IID_PPV_ARGS(&backbuffers_[i])));
}

// Cada Present correcto señala un turno. Con límite, porque una ventana tapada puede no señalarlo.
bool SecondGpuOutput::waitTurn(HANDLE stop) {
    const HANDLE handles[] = {stop, turn_.get()};
    while (!turnHeld_) {
        const DWORD result = WaitForMultipleObjects(2, handles, FALSE, 100);
        if (result == WAIT_OBJECT_0) return false;
        if (result != WAIT_OBJECT_0 + 1) {
            turnOwed_ = true;
            return true;
        }
        if (!turnOwed_) {
            turnHeld_ = true;
            break;
        }
        // Era el atrasado; falta el de este frame. Si no llega, el atrasado se perdió y este vale.
        turnOwed_ = false;
        const DWORD next = WaitForMultipleObjects(2, handles, FALSE, 100);
        turnHeld_ = true;
        if (next == WAIT_OBJECT_0) return false;
    }
    return WaitForSingleObject(stop, 0) != WAIT_OBJECT_0;
}

HRESULT SecondGpuOutput::present(UINT sync, UINT flags) {
    const bool tear = tearing_ && sync == 0 && (flags & DXGI_PRESENT_ALLOW_TEARING);
    const HRESULT hr = swapchain_->Present(sync, tear ? DXGI_PRESENT_ALLOW_TEARING : 0);
    if (SUCCEEDED(hr)) turnHeld_ = false;
    return hr;
}

HRESULT SecondGpuOutput::resize(UINT width, UINT height, DXGI_FORMAT format, UINT gameFlags) {
    backbuffers_.clear();
    const HRESULT hr = swapchain_->ResizeBuffers(kBuffers, width, height, format, realFlags(gameFlags));
    fetchBackbuffers();  // también si falló: la swapchain sigue con los anteriores
    return hr;
}
