// El dispositivo de Vulkan del juego. No es nuestro: solo se usan sus funciones, y tiene que vivir más que todo lo de aquí.
// Las funciones se piden al arrancar y no se enlaza vulkan-1.dll: el juego puede traer su propio cargador, y las que son
// parte de una versión nueva pueden existir solo con su nombre de extensión.
#pragma once

#include "common/errors.h"

#define VK_USE_PLATFORM_WIN32_KHR
#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include <vulkan/vulkan.h>

// Un error de Vulkan. Su código de Windows es el equivalente, para el resto del plugin.
class VulkanError : public HrError {
public:
    VulkanError(VkResult result, const char* what);
    VkResult result() const { return result_; }

private:
    VkResult result_;
};
inline void checkVk(VkResult r, const char* what) {
    if (r != VK_SUCCESS) throw VulkanError(r, what);
}
#define VK(expression) checkVk((expression), #expression)

class VulkanDevice {
public:
    // Lanza si falta alguna función: el dispositivo se creó sin las extensiones de vulkan_requirements.ini.
    VulkanDevice(VkPhysicalDevice gpu, VkDevice device);
    VulkanDevice(const VulkanDevice&) = delete;
    VulkanDevice& operator=(const VulkanDevice&) = delete;

    VkDevice handle() const { return device_; }
    // Qué GPU es, para encontrarla en DirectX 12.
    LUID luid() const { return luid_; }
    // Un tipo de memoria de los de bits, en la GPU si se puede.
    uint32_t memoryType(uint32_t bits) const;

#define MGPU_VK_FUNCTIONS(X) \
    X(vkAllocateCommandBuffers) X(vkAllocateMemory) X(vkBeginCommandBuffer) X(vkBindBufferMemory) X(vkBindImageMemory) \
    X(vkCmdCopyBufferToImage) X(vkCmdCopyImage) X(vkCmdCopyImageToBuffer) X(vkCmdPipelineBarrier) X(vkCreateBuffer) X(vkCreateCommandPool) \
    X(vkCreateImage) X(vkCreateSemaphore) X(vkDestroyBuffer) X(vkDestroyCommandPool) X(vkDestroyImage) X(vkDestroySemaphore) \
    X(vkEndCommandBuffer) X(vkFreeMemory) X(vkGetBufferMemoryRequirements) X(vkGetImageMemoryRequirements) X(vkQueueSubmit) X(vkQueueWaitIdle) \
    X(vkResetCommandBuffer) X(vkGetMemoryWin32HandlePropertiesKHR) X(vkImportSemaphoreWin32HandleKHR)
#define X(name) PFN_##name name = nullptr;
    MGPU_VK_FUNCTIONS(X)
#undef X

private:
    const VkDevice device_;
    LUID luid_{};
    VkPhysicalDeviceMemoryProperties memory_{};
};
