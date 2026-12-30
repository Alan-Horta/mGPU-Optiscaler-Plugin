// Una textura que ven DirectX 12 y Vulkan en la misma GPU: la crea DirectX 12 y Vulkan la importa, sin copiar nada.
// Para DirectX 12 está siempre en COMMON. Vulkan se la entrega en GENERAL a VK_QUEUE_FAMILY_EXTERNAL (medido en
// prototipos/026-vulkan). Su dueña espera a las dos GPUs antes de destruirla.
#pragma once

#include "adapters/d3d12/gpu_work.h"
#include "adapters/vulkan/vulkan_device.h"
#include "domain/frame_packet.h"

#include <memory>

class SharedImage {
public:
    // info: cómo la quiere Vulkan. Aquí se le ponen el tipo, el tamaño y de dónde sale la memoria; su pNext se respeta.
    // d3d12: el formato, sin sRGB.
    SharedImage(std::shared_ptr<const VulkanDevice> vulkan, ID3D12Device* device, DXGI_FORMAT d3d12, ImageSize size, VkImageCreateInfo info);
    ~SharedImage() { release(); }
    SharedImage(const SharedImage&) = delete;
    SharedImage& operator=(const SharedImage&) = delete;

    ID3D12Resource* resource() const { return resource_.Get(); }
    VkImage image() const { return image_; }

private:
    void import(ID3D12Device* device, const VkImageCreateInfo& info);
    void release();

    const std::shared_ptr<const VulkanDevice> vulkan_;
    ComPtr<ID3D12Resource> resource_;
    VkImage image_ = VK_NULL_HANDLE;
    VkDeviceMemory memory_ = VK_NULL_HANDLE;
};

// Barrera de todo contra todo. Con familias, la imagen cambia de dueño.
void imageBarrier(const VulkanDevice& vulkan, VkCommandBuffer list, VkImage image, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to,
                  uint32_t fromFamily = VK_QUEUE_FAMILY_IGNORED, uint32_t toFamily = VK_QUEUE_FAMILY_IGNORED);
