#include "adapters/vulkan/vulkan_input_copier.h"

#include "adapters/vulkan/formats.h"

#include <algorithm>

VulkanInputCopier::VulkanInputCopier(std::shared_ptr<const VulkanDevice> vulkan, ComPtr<ID3D12Device> device, uint32_t family)
    : vulkan_(std::move(vulkan)), device_(std::move(device)), family_(family) {}

ComPtr<ID3D12Resource> VulkanInputCopier::create(DXGI_FORMAT format, ImageSize size) {
    VkImageCreateInfo info{};
    info.format = vulkanFormatOf(format);
    info.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (info.format == VK_FORMAT_UNDEFINED) throw HrError(E_INVALIDARG, "format without a Vulkan equivalent");
    reserve(size);
    images_.push_back(std::make_unique<SharedImage>(vulkan_, device_.Get(), format, size, info));
    return images_.back()->resource();
}

// Para la imagen más grande que puede llegar, en 32 bits: todas las copias se crean del mismo tamaño.
void VulkanInputCopier::reserve(ImageSize size) {
    if (buffer_) return;
    try {
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size = VkDeviceSize{size.width} * size.height * 4;
        info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        VK(vulkan_->vkCreateBuffer(vulkan_->handle(), &info, nullptr, &buffer_));
        VkMemoryRequirements need;
        vulkan_->vkGetBufferMemoryRequirements(vulkan_->handle(), buffer_, &need);
        const VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, need.size, vulkan_->memoryType(need.memoryTypeBits)};
        VK(vulkan_->vkAllocateMemory(vulkan_->handle(), &allocation, nullptr, &memory_));
        VK(vulkan_->vkBindBufferMemory(vulkan_->handle(), buffer_, memory_, 0));
    } catch (...) {
        releaseBuffer();
        throw;
    }
}

void VulkanInputCopier::releaseBuffer() {
    vulkan_->vkDestroyBuffer(vulkan_->handle(), buffer_, nullptr);
    vulkan_->vkFreeMemory(vulkan_->handle(), memory_, nullptr);
    buffer_ = VK_NULL_HANDLE;
    memory_ = VK_NULL_HANDLE;
}

void VulkanInputCopier::copy(void* gameList, ID3D12Resource* target, const InputImage& from) {
    const auto shared = std::find_if(images_.begin(), images_.end(), [&](const auto& i) { return i->resource() == target; });
    if (shared == images_.end()) throw HrError(E_INVALIDARG, "that copy isn't one of these");
    const auto list = static_cast<VkCommandBuffer>(gameList);
    const auto source = static_cast<VkImage>(from.resource);
    const VkImage to = (*shared)->image();
    const auto layout = static_cast<VkImageLayout>(from.state);
    constexpr auto kSource = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, kTarget = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    const VkImageAspectFlags all = from.depth ? VK_IMAGE_ASPECT_DEPTH_BIT | (from.stencil ? VK_IMAGE_ASPECT_STENCIL_BIT : 0u) : VK_IMAGE_ASPECT_COLOR_BIT;
    const VkImageSubresourceLayers color{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    const VkExtent3D size{from.size.width, from.size.height, 1};

    if (layout != kSource) imageBarrier(*vulkan_, list, source, all, layout, kSource);
    imageBarrier(*vulkan_, list, to, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, kTarget);
    if (from.depth) {
        // Antes y después: el frame anterior pudo dejar el buffer a medio leer.
        const auto waitBuffer = [&] {
            const VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT};
            vulkan_->vkCmdPipelineBarrier(list, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &b, 0, nullptr, 0, nullptr);
        };
        const VkBufferImageCopy out{0, 0, 0, {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1}, {}, size}, in{0, 0, 0, color, {}, size};
        waitBuffer();
        vulkan_->vkCmdCopyImageToBuffer(list, source, kSource, buffer_, 1, &out);
        waitBuffer();
        vulkan_->vkCmdCopyBufferToImage(list, buffer_, to, kTarget, 1, &in);
    } else {
        const VkImageCopy region{color, {}, color, {}, size};
        vulkan_->vkCmdCopyImage(list, source, kSource, to, kTarget, 1, &region);
    }
    imageBarrier(*vulkan_, list, to, VK_IMAGE_ASPECT_COLOR_BIT, kTarget, VK_IMAGE_LAYOUT_GENERAL, family_, VK_QUEUE_FAMILY_EXTERNAL);
    if (layout != kSource) imageBarrier(*vulkan_, list, source, all, kSource, layout);
}
