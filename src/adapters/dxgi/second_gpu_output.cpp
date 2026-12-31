#include "adapters/dxgi/second_gpu_output.h"

#include "common/log.h"

namespace {

bool sameLuid(LUID a, LUID b) { return a.LowPart == b.LowPart && a.HighPart == b.HighPart; }

// La GPU que tiene conectado el monitor donde está la ventana. Se le pregunta a Windows y no a DXGI: en un
// juego que pide alto rendimiento, DXGI dice que las pantallas están en esa GPU aunque no sea así.
LUID gpuOfMonitor(HWND window) {
    MONITORINFOEXW monitor{};
    monitor.cbSize = sizeof(monitor);
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor)) HR(HRESULT_FROM_WIN32(GetLastError()));

    std::vector<DISPLAYCONFIG_PATH_INFO> paths;
    std::vector<DISPLAYCONFIG_MODE_INFO> modes;
    LONG result = ERROR_INSUFFICIENT_BUFFER;
    // El tamaño puede cambiar entre las dos llamadas si se conecta o apaga una pantalla.
    for (int attempt = 0; attempt < 3 && result == ERROR_INSUFFICIENT_BUFFER; ++attempt) {
        UINT32 pathCount = 0, modeCount = 0;
        HR(HRESULT_FROM_WIN32(GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pathCount, &modeCount)));
        paths.resize(pathCount);
        modes.resize(modeCount);
        result = QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &pathCount, paths.data(), &modeCount, modes.data(), nullptr);
        if (result == ERROR_SUCCESS) paths.resize(pathCount);
    }
    HR(HRESULT_FROM_WIN32(result));

    for (const auto& path : paths) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME name{};
        name.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof(name), path.sourceInfo.adapterId, path.sourceInfo.id};
        if (DisplayConfigGetDeviceInfo(&name.header) == ERROR_SUCCESS && wcscmp(name.viewGdiDeviceName, monitor.szDevice) == 0) {
            return path.sourceInfo.adapterId;
        }
    }
    throw HrError(DXGI_ERROR_NOT_FOUND, "Windows doesn't say which GPU has the window's monitor");
}

ComPtr<IDXGIAdapter1> adapterOf(LUID gpu, DXGI_ADAPTER_DESC1& found) {
    ComPtr<IDXGIFactory4> factory;  // propia: la del juego puede ser anterior a un cambio de monitores
    HR(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)));
    ComPtr<IDXGIAdapter1> adapter;
    HR(factory->EnumAdapterByLuid(gpu, IID_PPV_ARGS(&adapter)));
    HR(adapter->GetDesc1(&found));
    return adapter;
}

// En un juego con Streamline, su fábrica envuelve también esta salida. Se usa la de dentro: el overlay de Rockstar se
// engancha a esas envolturas y se queda con la primera que presenta. Si es esta, no arranca y el juego no pasa de cargar.
ComPtr<IDXGISwapChain4> behindStreamline(const ComPtr<IDXGISwapChain1>& created) {
    // StreamlineRetrieveBaseInterface, como en OptiScaler (Util::CheckForRealObject).
    constexpr GUID kBase = {0xadec44e2, 0x61f0, 0x45c3, {0xad, 0x9f, 0x1b, 0x37, 0x37, 0x92, 0x84, 0xff}};
    ComPtr<IUnknown> inside;
    ComPtr<IDXGISwapChain4> swapchain;
    if (SUCCEEDED(created->QueryInterface(kBase, reinterpret_cast<void**>(inside.GetAddressOf()))) && inside && SUCCEEDED(inside.As(&swapchain))) {
        logLine("the output came wrapped by Streamline: using the one inside");
        return swapchain;
    }
    HR(created.As(&swapchain));
    return swapchain;
}

}  // namespace

SecondGpuOutput::SecondGpuOutput(IDXGIFactory* factory, LUID gameGpu, HWND window, const DXGI_SWAP_CHAIN_DESC1& wanted,
                                 const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fullscreen, std::function<void()> onPresented)
    : onPresented_(std::move(onPresented)) {
    const LUID monitorGpu = gpuOfMonitor(window);
    if (sameLuid(monitorGpu, gameGpu)) {
        throw HrError(DXGI_ERROR_UNSUPPORTED, "the monitor is connected to the same GPU the game uses; it has to be on the other one");
    }
    DXGI_ADAPTER_DESC1 gpu{};
    const auto adapter = adapterOf(monitorGpu, gpu);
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
    swapchain_ = behindStreamline(sc);
    discreet_.emplace(queue_);  // después: al crear la swapchain, DXGI exige una directa
    HR(swapchain_->SetMaximumFrameLatency(1));
    turn_ = Handle(swapchain_->GetFrameLatencyWaitableObject());
    if (!turn_) throw HrError(E_FAIL, "the swapchain gave no waitable object");
    fetchBackbuffers();
    logLine("presenting on: %ls, tearing %s", gpu.Description, tearing_ ? "allowed" : "not available");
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

bool SecondGpuOutput::present(const PresentMode& mode) {
    const bool tear = tearing_ && mode.sync == 0 && (mode.flags & DXGI_PRESENT_ALLOW_TEARING);
    const HRESULT hr = swapchain_->Present(mode.sync, tear ? DXGI_PRESENT_ALLOW_TEARING : 0);
    // Mientras el juego no ajuste los buffers tras un cambio de pantalla, Present se niega.
    if (hr == DXGI_ERROR_INVALID_CALL) return false;
    check(hr, "Present on the second GPU");
    turnHeld_ = false;
    if (onPresented_) onPresented_();
    return true;
}

HRESULT SecondGpuOutput::resize(UINT width, UINT height, DXGI_FORMAT format, UINT gameFlags) {
    backbuffers_.clear();
    const HRESULT hr = swapchain_->ResizeBuffers(kBuffers, width, height, format, realFlags(gameFlags));
    fetchBackbuffers();  // también si falló: la swapchain sigue con los anteriores
    return hr;
}
