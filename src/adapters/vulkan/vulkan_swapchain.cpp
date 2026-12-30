#include "adapters/vulkan/vulkan_swapchain.h"

#include "adapters/vulkan/formats.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace {

// Lo que deja adelantarse DXGI a un juego que no pide otra cosa.
constexpr UINT kMaxFramesAhead = 3;

// Ejecuta body; si lanza, lo escribe en el registro y devuelve su error. Uno que no sea de Vulkan pide una swapchain nueva.
template <class F>
VkResult guardedVk(const char* where, F&& body) {
    try {
        return body();
    } catch (const VulkanError& e) {
        logLine("ERROR en %s: %s", where, e.what());
        return e.result();
    } catch (const std::exception& e) {
        logLine("ERROR en %s: %s", where, e.what());
        return VK_ERROR_OUT_OF_DATE_KHR;
    }
}

PresentMode modeOf(VkPresentModeKHR m) {
    if (m == VK_PRESENT_MODE_IMMEDIATE_KHR) return {0, DXGI_PRESENT_ALLOW_TEARING};
    if (m == VK_PRESENT_MODE_MAILBOX_KHR) return {0, 0};
    return {1, 0};
}

}  // namespace

VulkanSwapchain::VulkanSwapchain(std::shared_ptr<const VulkanDevice> vulkan, std::shared_ptr<GameOutput> output, VulkanGameQueue& queue, HWND window, SIZE client,
                                 const VkSwapchainCreateInfoKHR& info)
    : output_(std::move(output)), queue_(queue), window_(window), client_(client),
      concurrent_(info.imageSharingMode == VK_SHARING_MODE_CONCURRENT), mode_(modeOf(info.presentMode)), images_(std::max(info.minImageCount, 2u)) {
    VkImageCreateInfo image{};
    image.format = info.imageFormat;
    image.usage = info.imageUsage;
    image.sharingMode = info.imageSharingMode;
    image.queueFamilyIndexCount = info.queueFamilyIndexCount;
    image.pQueueFamilyIndices = info.pQueueFamilyIndices;
    VkImageFormatListCreateInfo formats{VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO};
    if (info.flags & VK_SWAPCHAIN_CREATE_MUTABLE_FORMAT_BIT_KHR) {
        image.flags = VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT | VK_IMAGE_CREATE_EXTENDED_USAGE_BIT;
        for (auto* next = static_cast<const VkBaseInStructure*>(info.pNext); next; next = next->pNext) {
            if (next->sType != formats.sType) continue;
            formats = *reinterpret_cast<const VkImageFormatListCreateInfo*>(next);
            formats.pNext = nullptr;
            image.pNext = &formats;
        }
    }
    const DXGI_SWAP_CHAIN_DESC1 real = output_->desc();
    std::vector<ID3D12Resource*> resources;
    for (uint32_t i = 0; i < images_.size(); ++i) {
        images_[i].image = std::make_unique<SharedImage>(vulkan, output_->gameDevice(), real.Format, ImageSize{real.Width, real.Height}, image);
        images_[i].image->resource()->SetName(L"mgpu-xefg buffer del juego");
        resources.push_back(images_[i].image->resource());
        free_.push_back(i);
    }

    if (const auto space = colorSpaceOf(info.imageColorSpace)) {
        const HRESULT hr = output_->forward([&](auto* s) { return s->SetColorSpace1(*space); });
        logLine("espacio de color %d -> 0x%08lX", *space, static_cast<unsigned long>(hr));
    }
    try {
        const auto lock = output_->lock();
        output_->attach(resources, [](unsigned) {});  // al juego no se le cuentan los pendientes: lo detiene waitBehind()
    } catch (...) {
        output_->shutdown();  // el recorrido pudo quedar hecho, y usa las imágenes
        throw;
    }
    logLine("juego de Vulkan: %u imágenes de %ux%u, formato %d (Vulkan %d), present mode %d, uso 0x%X", static_cast<unsigned>(images_.size()), real.Width, real.Height,
            real.Format, info.imageFormat, info.presentMode, info.imageUsage);
}

VulkanSwapchain::~VulkanSwapchain() {
    output_->shutdown();  // el cruce ya no lee las imágenes
    guardedVk("el cierre de Vulkan", [&] {
        queue_.drain();
        return VK_SUCCESS;
    });
}

VkResult VulkanSwapchain::images(uint32_t* count, VkImage* out) const {
    const auto all = static_cast<uint32_t>(images_.size());
    if (!out) {
        *count = all;
        return VK_SUCCESS;
    }
    *count = std::min(*count, all);
    for (uint32_t i = 0; i < *count; ++i) out[i] = images_[i].image->image();
    return *count < all ? VK_INCOMPLETE : VK_SUCCESS;
}

VkResult VulkanSwapchain::acquire(uint64_t timeoutNs, VkSemaphore semaphore, VkFence fence, uint32_t* index) {
    uint32_t i = 0;
    {
        // Solo falta si el juego las tiene todas sin presentar. "Para siempre" son 10 s: eso no se va a arreglar solo.
        std::unique_lock lock(freeMutex_);
        const auto limit = std::min(std::chrono::nanoseconds(static_cast<int64_t>(std::min<uint64_t>(timeoutNs, INT64_MAX))), std::chrono::nanoseconds(std::chrono::seconds(10)));
        if (!freed_.wait_for(lock, limit, [&] { return !free_.empty(); })) return timeoutNs ? VK_TIMEOUT : VK_NOT_READY;
        i = free_.front();
        free_.pop_front();
    }
    const VkResult result = guardedVk("vkAcquireNextImageKHR", [&] {
        const auto lock = output_->lock();
        if (!output_->ready()) return VK_ERROR_OUT_OF_DATE_KHR;
        queue_.whenFree(semaphore, fence, [&] {
            const Image& image = images_[i];
            if (image.busyUntil) output_->holdGameUntilSent(image.busyUntil);
            if (image.drawn > image.busyUntil) queue_.waitFor(queue_.drawn(), image.drawn);
        });
        return VK_SUCCESS;
    });
    if (result == VK_SUCCESS) {
        *index = i;
    } else {
        std::lock_guard lock(freeMutex_);
        free_.push_front(i);
    }
    return result;
}

VkResult VulkanSwapchain::present(VkQueue queue, uint32_t index, uint32_t waitCount, const VkSemaphore* waits) {
    if (index >= images_.size()) return VK_ERROR_OUT_OF_DATE_KHR;
    const VkResult result = guardedVk("vkQueuePresentKHR", [&] {
        const auto lock = output_->lock();
        if (!output_->ready() || FAILED(output_->failure())) {
            queue_.presenting(queue, VK_NULL_HANDLE, false, waitCount, waits);
            output_->discard();
            return VK_ERROR_OUT_OF_DATE_KHR;
        }
        queue_.presenting(queue, images_[index].image->image(), concurrent_, waitCount, waits);
        if (const UINT64 frame = output_->show(index, mode_)) images_[index].busyUntil = frame;
        images_[index].drawn = output_->frames();
        return VK_SUCCESS;
    });
    {
        std::lock_guard lock(freeMutex_);
        free_.push_back(index);
    }
    freed_.notify_one();
    if (result != VK_SUCCESS) return result;
    return guardedVk("la espera del juego", [&] {
        {
            const auto lock = output_->lock();
            output_->waitBehind(kMaxFramesAhead);
        }
        output_->pace();
        return resized() ? VK_SUBOPTIMAL_KHR : VK_SUCCESS;
    });
}

// Una swapchain de Vulkan mide lo que su ventana. Al cambiarla, el juego tiene que hacer otra; mientras, se ve estirada.
bool VulkanSwapchain::resized() const {
    RECT now{};
    return GetClientRect(window_, &now) && now.right && now.bottom && (now.right != client_.cx || now.bottom != client_.cy);
}

void VulkanSwapchain::setHdr(const VkHdrMetadataEXT& m) {
    const auto units = [](float v, double scale, double max) { return static_cast<UINT>(std::clamp(std::lround(v * scale), 0L, static_cast<long>(max))); };
    const auto point = [&](UINT16 (&to)[2], const VkXYColorEXT& c) {
        to[0] = static_cast<UINT16>(units(c.x, 50000, 65535));
        to[1] = static_cast<UINT16>(units(c.y, 50000, 65535));
    };
    DXGI_HDR_METADATA_HDR10 d{};
    point(d.RedPrimary, m.displayPrimaryRed);
    point(d.GreenPrimary, m.displayPrimaryGreen);
    point(d.BluePrimary, m.displayPrimaryBlue);
    point(d.WhitePoint, m.whitePoint);
    d.MaxMasteringLuminance = units(m.maxLuminance, 1, 100000);
    d.MinMasteringLuminance = units(m.minLuminance, 10000, 1e9);
    d.MaxContentLightLevel = static_cast<UINT16>(units(m.maxContentLightLevel, 1, 65535));
    d.MaxFrameAverageLightLevel = static_cast<UINT16>(units(m.maxFrameAverageLightLevel, 1, 65535));
    output_->forward([&](auto* s) { return s->SetHDRMetaData(DXGI_HDR_METADATA_TYPE_HDR10, sizeof(d), &d); });
}
