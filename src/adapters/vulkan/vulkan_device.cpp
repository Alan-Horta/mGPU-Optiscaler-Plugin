#include "adapters/vulkan/vulkan_device.h"

#include <dxgi.h>

#include <cstring>
#include <string>

namespace {

HRESULT windowsCode(VkResult r) {
    switch (r) {
        case VK_ERROR_DEVICE_LOST: return DXGI_ERROR_DEVICE_REMOVED;
        case VK_ERROR_OUT_OF_HOST_MEMORY:
        case VK_ERROR_OUT_OF_DEVICE_MEMORY: return E_OUTOFMEMORY;
        default: return E_FAIL;
    }
}

template <class F>
F exported(const char* name) {
    const HMODULE loader = GetModuleHandleW(L"vulkan-1.dll");
    return loader ? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(loader, name))) : nullptr;
}

}  // namespace

VulkanError::VulkanError(VkResult result, const char* what)
    : HrError(windowsCode(result), std::string(what) + " -> VkResult " + std::to_string(result)), result_(result) {}

VulkanDevice::VulkanDevice(VkPhysicalDevice gpu, VkDevice device) : device_(device) {
    const auto get = exported<PFN_vkGetDeviceProcAddr>("vkGetDeviceProcAddr");
    const auto properties = exported<PFN_vkGetPhysicalDeviceProperties2>("vkGetPhysicalDeviceProperties2");
    const auto memory = exported<PFN_vkGetPhysicalDeviceMemoryProperties>("vkGetPhysicalDeviceMemoryProperties");
    if (!get || !properties || !memory) throw HrError(E_NOINTERFACE, "vulkan-1.dll no está o es anterior a Vulkan 1.1");
#define X(name) \
    name = reinterpret_cast<PFN_##name>(get(device, #name)); \
    if (!name) throw HrError(E_NOINTERFACE, "al dispositivo de Vulkan le falta " #name);
    MGPU_VK_FUNCTIONS(X)
#undef X

    VkPhysicalDeviceIDProperties id{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
    VkPhysicalDeviceProperties2 all{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &id};
    properties(gpu, &all);
    if (!id.deviceLUIDValid) throw HrError(E_FAIL, "Vulkan no dice qué GPU usa el juego");
    static_assert(sizeof(luid_) == VK_LUID_SIZE);
    std::memcpy(&luid_, id.deviceLUID, sizeof(luid_));
    memory(gpu, &memory_);
}

uint32_t VulkanDevice::memoryType(uint32_t bits) const {
    for (const VkMemoryPropertyFlags wanted : {VkMemoryPropertyFlags{VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT}, VkMemoryPropertyFlags{0}}) {
        for (uint32_t i = 0; i < memory_.memoryTypeCount; ++i) {
            if (bits & (1u << i) && (memory_.memoryTypes[i].propertyFlags & wanted) == wanted) return i;
        }
    }
    throw VulkanError(VK_ERROR_OUT_OF_DEVICE_MEMORY, "ningún tipo de memoria de Vulkan sirve");
}
