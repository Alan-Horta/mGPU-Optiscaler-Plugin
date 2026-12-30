// La salida real: swapchain, cola y dispositivo de la GPU que tiene conectado el monitor.
// Es dueña de los tres. Los backbuffers solo los toca el hilo que presenta; para cambiar de
// tamaño ese hilo debe estar parado y la cola vacía.
#pragma once

#include "adapters/d3d12/gpu_work.h"
#include "adapters/dxgi/discreet_queue.h"
#include "common/handle.h"
#include "ports/presenter.h"

#include <dxgi1_6.h>

#include <functional>
#include <optional>
#include <vector>

class SecondGpuOutput {
public:
    // Falla si el monitor de la ventana no está en una GPU distinta a la del juego.
    // onPresented (opcional): tras cada imagen que sale, en el hilo que presenta; tiene que volver enseguida.
    SecondGpuOutput(IDXGIFactory* factory, LUID gameGpu, HWND window, const DXGI_SWAP_CHAIN_DESC1& wanted,
                    const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fullscreen, std::function<void()> onPresented);

    // Ver Presenter.
    bool waitTurn(HANDLE stop);
    bool present(const PresentMode& mode);

    ID3D12Resource* backbuffer() const { return backbuffers_[swapchain_->GetCurrentBackBufferIndex()].Get(); }
    HRESULT resize(UINT width, UINT height, DXGI_FORMAT format, UINT gameFlags);

    ID3D12Device* device() const { return device_.Get(); }
    ID3D12CommandQueue* queue() const { return queue_.Get(); }
    IDXGISwapChain4* swapchain() const { return swapchain_.Get(); }

private:
    static constexpr UINT kBuffers = 3;
    void fetchBackbuffers();
    UINT realFlags(UINT gameFlags) const;

    const std::function<void()> onPresented_;
    ComPtr<ID3D12Device> device_;
    ComPtr<ID3D12CommandQueue> queue_;
    std::optional<DiscreetQueue> discreet_;  // para los overlays; dura más que la swapchain, que al soltarse aún puede usar la cola
    ComPtr<IDXGISwapChain4> swapchain_;
    Handle turn_;
    bool turnHeld_ = false;  // turno ya consumido y sin usar
    bool turnOwed_ = false;  // se presentó sin turno: falta consumir el que llegue tarde
    std::vector<ComPtr<ID3D12Resource>> backbuffers_;
    bool tearing_ = false;
};
