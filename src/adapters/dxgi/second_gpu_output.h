// La salida real: swapchain, cola y dispositivo de la GPU que tiene conectado el monitor.
// Es dueña de los tres. Los backbuffers solo los toca el hilo que presenta; para cambiar de
// tamaño ese hilo debe estar parado y la cola vacía.
#pragma once

#include "../support.h"

#include <vector>

class SecondGpuOutput {
public:
    // Falla si el monitor de la ventana no está en una GPU distinta a la del juego.
    SecondGpuOutput(IDXGIFactory* factory, LUID gameGpu, HWND window, const DXGI_SWAP_CHAIN_DESC1& wanted,
                    const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fullscreen);

    // Espera a que la pantalla acepte otro frame. false si llegó stop.
    bool waitTurn(HANDLE stop);
    ID3D12Resource* backbuffer() const { return backbuffers_[swapchain_->GetCurrentBackBufferIndex()].Get(); }
    HRESULT present(UINT sync, UINT flags);
    HRESULT resize(UINT width, UINT height, DXGI_FORMAT format, UINT gameFlags);

    ID3D12Device* device() const { return device_.Get(); }
    ID3D12CommandQueue* queue() const { return queue_.Get(); }
    IDXGISwapChain4* swapchain() const { return swapchain_.Get(); }
    void drainQueue() { drain(device_.Get(), queue_.Get(), "GPU que presenta"); }

private:
    static constexpr UINT kBuffers = 3;
    void fetchBackbuffers();
    UINT realFlags(UINT gameFlags) const;

    ComPtr<ID3D12Device> device_;
    ComPtr<ID3D12CommandQueue> queue_;
    ComPtr<IDXGISwapChain4> swapchain_;
    Handle turn_;
    bool turnHeld_ = false;  // turno ya consumido y sin usar
    bool turnOwed_ = false;  // se presentó sin turno: falta consumir el que llegue tarde
    std::vector<ComPtr<ID3D12Resource>> backbuffers_;
    bool tearing_ = false;
};
