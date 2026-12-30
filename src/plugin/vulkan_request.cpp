#include "plugin/vulkan_request.h"

#include "adapters/vulkan/formats.h"

#include <vk/ffx_api_vk.h>

namespace {

// La swapchain vive lo que su contexto: OptiScaler lo destruye y lo crea otra vez para cada una.
VkResult createNothing(VkDevice, const VkSwapchainCreateInfoKHR*, const VkAllocationCallbacks*, VkSwapchainKHR*, void*) { return VK_ERROR_INITIALIZATION_FAILED; }
// OptiScaler la llama después de destruir el contexto, cuando ya no existe.
void destroyNothing(VkDevice, VkSwapchainKHR, const VkAllocationCallbacks*, void*) {}

VkResult VKAPI_CALL getImages(VkDevice, VkSwapchainKHR s, uint32_t* count, VkImage* images) { return VulkanSwapchain::from(s).images(count, images); }
VkResult VKAPI_CALL acquire(VkDevice, VkSwapchainKHR s, uint64_t timeout, VkSemaphore semaphore, VkFence fence, uint32_t* index) {
    return VulkanSwapchain::from(s).acquire(timeout, semaphore, fence, index);
}
VkResult VKAPI_CALL present(VkQueue queue, const VkPresentInfoKHR* p) {
    // Una sola: OptiScaler no manda aquí las de otras ventanas.
    if (!p || p->swapchainCount != 1) return VK_ERROR_OUT_OF_DATE_KHR;
    const VkResult result = VulkanSwapchain::from(p->pSwapchains[0]).present(queue, p->pImageIndices[0], p->waitSemaphoreCount, p->pWaitSemaphores);
    if (p->pResults) p->pResults[0] = result;
    return result;
}
void VKAPI_CALL setHdr(VkDevice, uint32_t count, const VkSwapchainKHR* swapchains, const VkHdrMetadataEXT* metadata) {
    for (uint32_t i = 0; i < count; ++i) VulkanSwapchain::from(swapchains[i]).setHdr(metadata[i]);
}
uint64_t presentCount(VkSwapchainKHR s) { return VulkanSwapchain::from(s).presents(); }

}  // namespace

std::optional<VulkanRequest> VulkanRequest::from(const ffxCreateContextDescHeader& header, HWND window) {
    if (header.type != FFX_API_CREATE_CONTEXT_DESC_TYPE_FGSWAPCHAIN_VK) return std::nullopt;
    const auto& d = *reinterpret_cast<const ffxCreateContextDescFrameGenerationSwapChainVK*>(&header);
    if (!d.physicalDevice || !d.device || !d.swapchain || !d.gameQueue.queue || !d.imageAcquireQueue.queue) throw HrError(E_INVALIDARG, "faltan datos de Vulkan");
    if (!window) throw HrError(E_INVALIDARG, "OptiScaler no dijo cuál es la ventana del juego: hace falta el que viene con el plugin");
    const VkSwapchainCreateInfoKHR& info = d.createInfo;
    VulkanRequest r;
    r.desc.Format = screenFormatOf(info.imageFormat);
    if (r.desc.Format == DXGI_FORMAT_UNKNOWN) throw HrError(E_INVALIDARG, "formato de pantalla de Vulkan no soportado: " + std::to_string(info.imageFormat));
    if (!colorSpaceOf(info.imageColorSpace)) throw HrError(E_INVALIDARG, "espacio de color de Vulkan no soportado: " + std::to_string(info.imageColorSpace));
    if (info.imageArrayLayers > 1) throw HrError(E_INVALIDARG, "pantalla en estéreo no soportada");
    r.device = std::make_shared<VulkanDevice>(d.physicalDevice, d.device);
    r.game = {d.gameQueue.queue, d.gameQueue.familyIndex};
    r.acquire = {d.imageAcquireQueue.queue, d.imageAcquireQueue.familyIndex};
    r.window = window;
    RECT area{};
    GetClientRect(window, &area);
    r.client = {area.right, area.bottom};
    r.info = info;
    r.out = d.swapchain;
    r.desc.Width = info.imageExtent.width;
    r.desc.Height = info.imageExtent.height;
    r.desc.SampleDesc.Count = 1;
    r.desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    r.desc.BufferCount = info.minImageCount;
    r.desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    return r;
}

bool answerVulkanQuery(ffxQueryDescHeader& header) {
    if (header.type != FFX_API_QUERY_DESC_TYPE_FGSWAPCHAIN_FUNCTIONS_VK) return false;
    auto& q = *reinterpret_cast<ffxQueryDescSwapchainReplacementFunctionsVK*>(&header);
    q.pOutCreateSwapchainFFXAPI = createNothing;
    q.pOutDestroySwapchainFFXAPI = destroyNothing;
    q.pOutGetSwapchainImagesKHR = getImages;
    q.pOutAcquireNextImageKHR = acquire;
    q.pOutQueuePresentKHR = present;
    q.pOutSetHdrMetadataEXT = setHdr;
    q.pOutGetLastPresentCountFFXAPI = presentCount;
    return true;
}
