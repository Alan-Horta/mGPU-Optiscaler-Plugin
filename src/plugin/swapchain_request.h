// Lo que pide OptiScaler al crear la salida, igual para las dos formas que tiene ffx.
#pragma once

#include <windows.h>

#include <d3d12.h>
#include <dxgi1_6.h>

#include <ffx_api.h>
#include <dx12/ffx_api_dx12.h>

#include <optional>

struct SwapChainRequest {
    IDXGIFactory* factory = nullptr;
    ID3D12CommandQueue* gameQueue = nullptr;
    HWND window = nullptr;
    DXGI_SWAP_CHAIN_DESC1 desc{};
    std::optional<DXGI_SWAP_CHAIN_FULLSCREEN_DESC> fullscreen;
    IDXGISwapChain4** out = nullptr;

    // Vacío si falta algún dato.
    static std::optional<SwapChainRequest> from(const ffxCreateContextDescFrameGenerationSwapChainForHwndDX12& d);
    static std::optional<SwapChainRequest> from(const ffxCreateContextDescFrameGenerationSwapChainNewDX12& d);
};
