#include "adapters/dxgi/second_gpu_output.h"

#include "adapters/dxgi/gpu_choice.h"
#include "common/log.h"

namespace {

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

SecondGpuOutput::SecondGpuOutput(IDXGIFactory* factory, ComPtr<ID3D12Device> device, HWND window, const DXGI_SWAP_CHAIN_DESC1& wanted,
                                 const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fullscreen, std::function<void()> onPresented)
    : onPresented_(std::move(onPresented)), device_(std::move(device)) {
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
    DXGI_ADAPTER_DESC1 found{};
    adapterOf(device_->GetAdapterLuid(), found);
    logLine("presenting on: %ls, tearing %s", found.Description, tearing_ ? "allowed" : "not available");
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
