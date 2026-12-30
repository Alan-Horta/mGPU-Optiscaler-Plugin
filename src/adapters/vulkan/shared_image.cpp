#include "adapters/vulkan/shared_image.h"

#include "common/handle.h"

namespace {

ComPtr<ID3D12Resource> createShared(ID3D12Device* device, DXGI_FORMAT format, ImageSize size, bool storage) {
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width = size.width;
    d.Height = size.height;
    d.DepthOrArraySize = d.MipLevels = 1;
    d.Format = format;
    d.SampleDesc.Count = 1;
    d.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET | D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS;
    if (storage) d.Flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    ComPtr<ID3D12Resource> texture;
    HR(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_SHARED, &d, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&texture)));
    return texture;
}

}  // namespace

SharedImage::SharedImage(std::shared_ptr<const VulkanDevice> vulkan, ID3D12Device* device, DXGI_FORMAT d3d12, ImageSize size, VkImageCreateInfo info)
    : vulkan_(std::move(vulkan)), resource_(createShared(device, d3d12, size, (info.usage & VK_IMAGE_USAGE_STORAGE_BIT) != 0)) {
    info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    info.imageType = VK_IMAGE_TYPE_2D;
    info.extent = {size.width, size.height, 1};
    info.mipLevels = info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    try {
        import(device, info);
    } catch (...) {
        release();
        throw;
    }
}

void SharedImage::import(ID3D12Device* device, const VkImageCreateInfo& wanted) {
    constexpr auto kType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D12_RESOURCE_BIT;
    const VkExternalMemoryImageCreateInfo external{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO, wanted.pNext, kType};
    VkImageCreateInfo info = wanted;
    info.pNext = &external;
    VK(vulkan_->vkCreateImage(vulkan_->handle(), &info, nullptr, &image_));

    HANDLE raw = nullptr;
    HR(device->CreateSharedHandle(resource_.Get(), nullptr, GENERIC_ALL, nullptr, &raw));
    const Handle shared(raw);  // Vulkan no se queda con él
    VkMemoryRequirements need;
    vulkan_->vkGetImageMemoryRequirements(vulkan_->handle(), image_, &need);
    VkMemoryWin32HandlePropertiesKHR properties{VK_STRUCTURE_TYPE_MEMORY_WIN32_HANDLE_PROPERTIES_KHR};
    VK(vulkan_->vkGetMemoryWin32HandlePropertiesKHR(vulkan_->handle(), kType, raw, &properties));

    const VkMemoryDedicatedAllocateInfo dedicated{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO, nullptr, image_};
    const VkImportMemoryWin32HandleInfoKHR import{VK_STRUCTURE_TYPE_IMPORT_MEMORY_WIN32_HANDLE_INFO_KHR, &dedicated, kType, raw};
    const VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &import, need.size,
                                          vulkan_->memoryType(need.memoryTypeBits & properties.memoryTypeBits)};
    VK(vulkan_->vkAllocateMemory(vulkan_->handle(), &allocation, nullptr, &memory_));
    VK(vulkan_->vkBindImageMemory(vulkan_->handle(), image_, memory_, 0));
}

void SharedImage::release() {
    vulkan_->vkDestroyImage(vulkan_->handle(), image_, nullptr);  // con nulos no hacen nada
    vulkan_->vkFreeMemory(vulkan_->handle(), memory_, nullptr);
}

void imageBarrier(const VulkanDevice& vulkan, VkCommandBuffer list, VkImage image, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to,
                  uint32_t fromFamily, uint32_t toFamily) {
    const VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT,
                                 from, to, fromFamily, toFamily, image, {aspect, 0, 1, 0, 1}};
    vulkan.vkCmdPipelineBarrier(list, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
}
