// Copia los datos de un juego de Vulkan a texturas que también ve DirectX 12, dentro de su lista de comandos.
// La profundidad pasa por un buffer: Vulkan no la copia directo a una textura de color.
#pragma once

#include "adapters/d3d12/input_copier.h"
#include "adapters/vulkan/shared_image.h"

#include <memory>
#include <vector>

class VulkanInputCopier final : public InputCopier {
public:
    // family: la de las listas que llegan a copy().
    VulkanInputCopier(std::shared_ptr<const VulkanDevice> vulkan, ComPtr<ID3D12Device> device, uint32_t family);
    ~VulkanInputCopier() override { releaseBuffer(); }

    ComPtr<ID3D12Resource> create(DXGI_FORMAT format, ImageSize size) override;
    // Las listas se tienen que enviar en el orden en que se graban, a la misma cola: comparten el buffer.
    void copy(void* list, ID3D12Resource* to, const InputImage& from) override;

private:
    void reserve(ImageSize size);
    void releaseBuffer();

    const std::shared_ptr<const VulkanDevice> vulkan_;
    const ComPtr<ID3D12Device> device_;
    const uint32_t family_;
    // Lo de create(). Vive lo que la salida: en Vulkan, cambiar de tamaño es hacer otra.
    std::vector<std::unique_ptr<SharedImage>> images_;
    VkBuffer buffer_ = VK_NULL_HANDLE;  // de paso, para la profundidad; lo usa una copia a la vez
    VkDeviceMemory memory_ = VK_NULL_HANDLE;
};
