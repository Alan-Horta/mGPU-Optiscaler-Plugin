#include "adapters/vulkan/vulkan_game_queue.h"

#include "adapters/vulkan/shared_image.h"

#include <algorithm>

VulkanGameQueue::VulkanGameQueue(std::shared_ptr<const VulkanDevice> vulkan, ComPtr<ID3D12Device> device, VulkanQueue game, VulkanQueue acquire)
    : GameQueue(std::move(device), D3D12_FENCE_FLAG_SHARED), vulkan_(std::move(vulkan)), game_(game), acquire_(acquire) {
    try {
        drawnInVulkan_ = import(drawn());
        const VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, game_.family};
        VK(vulkan_->vkCreateCommandPool(vulkan_->handle(), &pool, nullptr, &pool_));
        for (List& l : lists_) {
            const VkCommandBufferAllocateInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool_, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
            VK(vulkan_->vkAllocateCommandBuffers(vulkan_->handle(), &info, &l.commands));
        }
    } catch (...) {
        release();
        throw;
    }
}

VulkanGameQueue::~VulkanGameQueue() {
    try {
        drain();
    } catch (const std::exception&) {
        // La GPU se perdió: ya no usa nada de esto.
    }
    release();
}

void VulkanGameQueue::release() {
    vulkan_->vkDestroyCommandPool(vulkan_->handle(), pool_, nullptr);
    for (const Imported& i : imported_) vulkan_->vkDestroySemaphore(vulkan_->handle(), i.semaphore, nullptr);
}

VkSemaphore VulkanGameQueue::import(ID3D12Fence* fence) {
    for (const Imported& i : imported_) {
        if (i.fence.Get() == fence) return i.semaphore;
    }
    const VkSemaphoreTypeCreateInfo type{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO, nullptr, VK_SEMAPHORE_TYPE_TIMELINE};
    const VkSemaphoreCreateInfo info{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &type};
    HANDLE raw = nullptr;
    HR(device()->CreateSharedHandle(fence, nullptr, GENERIC_ALL, nullptr, &raw));
    const Handle shared(raw);
    VkSemaphore semaphore = VK_NULL_HANDLE;
    VK(vulkan_->vkCreateSemaphore(vulkan_->handle(), &info, nullptr, &semaphore));
    const VkImportSemaphoreWin32HandleInfoKHR from{VK_STRUCTURE_TYPE_IMPORT_SEMAPHORE_WIN32_HANDLE_INFO_KHR, nullptr, semaphore, 0,
                                                   VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_D3D12_FENCE_BIT, raw};
    if (const VkResult r = vulkan_->vkImportSemaphoreWin32HandleKHR(vulkan_->handle(), &from); r != VK_SUCCESS) {
        // Sin importar no lo señala nadie: guardarlo dejaría una cola esperando para siempre.
        vulkan_->vkDestroySemaphore(vulkan_->handle(), semaphore, nullptr);
        throw VulkanError(r, "vkImportSemaphoreWin32HandleKHR");
    }
    imported_.push_back({fence, semaphore});
    return semaphore;
}

void VulkanGameQueue::submit(VkQueue queue, const std::vector<Point>& waits, VkCommandBuffer list, const std::vector<Point>& signals, VkFence fence) {
    std::vector<VkSemaphore> waited, signaled;
    std::vector<uint64_t> waitedValues, signaledValues;
    for (const Point& p : waits) waited.push_back(p.semaphore), waitedValues.push_back(p.value);
    for (const Point& p : signals) signaled.push_back(p.semaphore), signaledValues.push_back(p.value);
    const std::vector<VkPipelineStageFlags> stages(waits.size(), VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
    const auto count = [](const auto& v) { return static_cast<uint32_t>(v.size()); };
    const VkTimelineSemaphoreSubmitInfo timeline{VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO, nullptr, count(waitedValues), waitedValues.data(),
                                                 count(signaledValues), signaledValues.data()};
    const VkSubmitInfo info{VK_STRUCTURE_TYPE_SUBMIT_INFO, &timeline, count(waited), waited.data(), stages.data(), list ? 1u : 0u, &list, count(signaled), signaled.data()};
    VK(vulkan_->vkQueueSubmit(queue, 1, &info, fence));
}

void VulkanGameQueue::presenting(VkQueue queue, VkImage image, bool concurrent, uint32_t count, const VkSemaphore* waits) {
    presentQueue_ = queue;
    presentImage_ = image;
    presentConcurrent_ = concurrent;
    presentWaits_.clear();
    for (uint32_t i = 0; i < count; ++i) presentWaits_.push_back({waits[i], 0});
}

void VulkanGameQueue::markDrawn(UINT64 seq) {
    // De otra cola no se sabe la familia, y la lista es de la nuestra: va sin ella. El aviso ya hace visible lo dibujado.
    const VkCommandBuffer list = presentImage_ && presentQueue_ == game_.queue ? handOver(presentImage_, seq) : VK_NULL_HANDLE;
    submit(presentQueue_, std::exchange(presentWaits_, {}), list, {{drawnInVulkan_, seq}});
    lastDrawn_ = seq;
}

// Le pasa la imagen a DirectX 12.
VkCommandBuffer VulkanGameQueue::handOver(VkImage image, UINT64 seq) {
    List& l = lists_[seq % lists_.size()];
    if (l.usedBy) waitDrawn(l.usedBy);
    if (completed(drawn()) < l.usedBy) return VK_NULL_HANDLE;  // la GPU del juego lleva un segundo en lo mismo
    VK(vulkan_->vkResetCommandBuffer(l.commands, 0));
    const VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    VK(vulkan_->vkBeginCommandBuffer(l.commands, &begin));
    imageBarrier(*vulkan_, l.commands, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_IMAGE_LAYOUT_GENERAL,
                 presentConcurrent_ ? VK_QUEUE_FAMILY_IGNORED : game_.family, VK_QUEUE_FAMILY_EXTERNAL);
    VK(vulkan_->vkEndCommandBuffer(l.commands));
    l.usedBy = seq;
    return l.commands;
}

void VulkanGameQueue::whenFree(VkSemaphore semaphore, VkFence fence, const std::function<void()>& holds) {
    std::vector<Point> waits;
    holds_ = &waits;
    try {
        holds();
    } catch (...) {
        holds_ = nullptr;
        throw;
    }
    holds_ = nullptr;
    std::vector<Point> signals;
    if (semaphore) signals.push_back({semaphore, 0});
    if (semaphore || fence) submit(acquire_.queue, waits, VK_NULL_HANDLE, signals, fence);
}

void VulkanGameQueue::waitFor(ID3D12Fence* fence, UINT64 value) {
    if (completed(fence) >= value) return;
    const Point point{import(fence), value};
    if (holds_) holds_->push_back(point);
    else submit(game_.queue, {point}, VK_NULL_HANDLE, {});
}

// La cola del juego puede estar usándola otro hilo suyo: solo se espera lo enviado con cada Present.
void VulkanGameQueue::drain() {
    VK(vulkan_->vkQueueWaitIdle(acquire_.queue));
    for (int i = 0; i < 5 && completed(drawn()) < lastDrawn_; ++i) waitDrawn(lastDrawn_);
    if (completed(drawn()) < lastDrawn_) throw HrError(HRESULT_FROM_WIN32(WAIT_TIMEOUT), "the game's GPU doesn't finish");
}
