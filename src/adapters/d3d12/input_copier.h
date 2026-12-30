// Copia los datos del juego a texturas de D3D12 en su GPU, con la lista de comandos del juego. Una por API.
#pragma once

#include "adapters/d3d12/gpu_work.h"
#include "domain/frame_packet.h"

// Una imagen del juego. resource y state son los de su API: ID3D12Resource* y D3D12_RESOURCE_STATES, o VkImage y VkImageLayout.
struct InputImage {
    void* resource = nullptr;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    ImageSize size;
    UINT state = 0;
    bool plain = true;                    // de dos dimensiones y sin MSAA; otra cosa no se puede copiar así
    bool depth = false, stencil = false;  // solo Vulkan: qué partes tiene, si no es de color
};

class InputCopier {
public:
    virtual ~InputCopier() = default;
    // Donde dejar copias de ese formato. Está en COMMON salvo mientras la escribe copy().
    virtual ComPtr<ID3D12Resource> create(DXGI_FORMAT format, ImageSize size) = 0;
    // to salió de create(). from queda en el estado en que llegó.
    virtual void copy(void* list, ID3D12Resource* to, const InputImage& from) = 0;
};

class D3D12InputCopier final : public InputCopier {
public:
    explicit D3D12InputCopier(ID3D12Device* device) : device_(device) {}
    ComPtr<ID3D12Resource> create(DXGI_FORMAT format, ImageSize size) override {
        return createTexture(device_.Get(), format, size.width, size.height, D3D12_RESOURCE_STATE_COMMON);
    }
    void copy(void* list, ID3D12Resource* to, const InputImage& from) override;

    static InputImage describe(ID3D12Resource* image, D3D12_RESOURCE_STATES state);

private:
    const ComPtr<ID3D12Device> device_;
};
