// Hace de juego: dibuja en la GPU principal y presenta en la swapchain que le den. Cambia el
// tamaño y recrea la swapchain una vez. Uso: juego.exe [--debug] [--seconds <s>]

#include "comun.h"

#include <cwchar>

namespace {

LRESULT CALLBACK windowProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_CLOSE) return 0;
    return DefWindowProcW(w, m, wp, lp);
}

ComPtr<IDXGISwapChain3> createSwapChain(IDXGIFactory4* factory, ID3D12CommandQueue* queue, HWND window) {
    DXGI_SWAP_CHAIN_DESC1 d{};
    d.Width = 1280;
    d.Height = 720;
    d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    d.BufferCount = 3;
    d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    ComPtr<IDXGISwapChain1> sc;
    HR(factory->CreateSwapChainForHwnd(queue, window, &d, nullptr, nullptr, &sc));
    ComPtr<IDXGISwapChain3> result;
    HR(sc.As(&result));
    return result;
}

int run(bool debugLayer, double seconds) {
    if (debugLayer) {
        ComPtr<ID3D12Debug> debug;
        HR(D3D12GetDebugInterface(IID_PPV_ARGS(&debug)));
        debug->EnableDebugLayer();
    }
    ComPtr<IDXGIFactory4> factory;
    HR(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)));
    ComPtr<IDXGIAdapter1> adapter;
    ComPtr<ID3D12Device> device;
    for (UINT i = 0; !device && factory->EnumAdapters1(i, &adapter) == S_OK; ++i) {
        DXGI_ADAPTER_DESC1 d{};
        HR(adapter->GetDesc1(&d));
        if (d.VendorId != 0x10DE) continue;
        std::printf("juego en: %ls\n", d.Description);
        HR(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device)));
    }
    if (!device) throw std::runtime_error("no hay GPU NVIDIA para el juego");
    D3D12_COMMAND_QUEUE_DESC qd{};
    ComPtr<ID3D12CommandQueue> queue;
    HR(device->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue)));

    WNDCLASSW wc{};
    wc.lpfnWndProc = windowProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"juego005";
    RegisterClassW(&wc);
    const HWND window = CreateWindowExW(0, wc.lpszClassName, L"juego005", WS_POPUP | WS_VISIBLE, 200, 200, 1280, 720,
                                        nullptr, nullptr, wc.hInstance, nullptr);
    if (!window) throw std::runtime_error("CreateWindow falló");

    Painter painter;
    painter.create(device.Get(), queue.Get());
    auto swapchain = createSwapChain(factory.Get(), queue.Get(), window);
    const UINT frames = static_cast<UINT>(seconds * 60.0);
    for (UINT frame = 0; frame < frames; ++frame) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (frame == frames / 3) {
            HR(swapchain->ResizeBuffers(3, 1024, 576, DXGI_FORMAT_UNKNOWN, 0));
            std::puts("tamaño cambiado");
        }
        if (frame == frames * 2 / 3) {
            swapchain.Reset();
            swapchain = createSwapChain(factory.Get(), queue.Get(), window);
            std::puts("swapchain recreada");
        }
        ComPtr<ID3D12Resource> buffer;
        HR(swapchain->GetBuffer(swapchain->GetCurrentBackBufferIndex(), IID_PPV_ARGS(&buffer)));
        ComPtr<ID3D12Device> owner;
        HR(buffer->GetDevice(IID_PPV_ARGS(&owner)));
        const LUID a = owner->GetAdapterLuid(), b = device->GetAdapterLuid();
        if (a.LowPart != b.LowPart || a.HighPart != b.HighPart) throw std::runtime_error("el buffer no es de la GPU del juego");
        painter.clear(buffer.Get(), {0.5f, 0.0f, 0.0f, 1.0f});
        HR(swapchain->Present(1, 0));
        HR(device->GetDeviceRemovedReason());
    }
    swapchain.Reset();
    const size_t bad = reportErrors(device.Get(), "GPU del juego");
    std::printf("%u frames\n", frames);
    return bad ? 1 : 0;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    bool debugLayer = false;
    double seconds = 9.0;
    for (int i = 1; i < argc; ++i) {
        if (!std::wcscmp(argv[i], L"--debug")) debugLayer = true;
        else if (!std::wcscmp(argv[i], L"--seconds") && i + 1 < argc) seconds = std::wcstod(argv[++i], nullptr);
    }
    try {
        return run(debugLayer, seconds);
    } catch (const std::exception& e) {
        std::printf("ERROR: %s\n", e.what());
        return 1;
    }
}
