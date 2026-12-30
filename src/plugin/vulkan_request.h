// Lo que pide OptiScaler al crear la salida de un juego de Vulkan, y las funciones que le da a cambio.
// Los headers de FidelityFX para Vulkan y para DirectX 12 no se pueden incluir juntos: los de Vulkan se quedan en el .cpp.
#pragma once

#include "adapters/vulkan/vulkan_swapchain.h"

#include <ffx_api.h>

#include <memory>
#include <optional>

struct VulkanRequest {
    std::shared_ptr<const VulkanDevice> device;
    VulkanQueue game, acquire;
    HWND window = nullptr;
    SIZE client{};  // de la ventana
    void (*onPresented)() = nullptr;  // ver OptiFgSetPresentCallback
    DXGI_SWAP_CHAIN_DESC1 desc{};  // la salida real que hace falta
    VkSwapchainCreateInfoKHR info{};
    VkSwapchainKHR* out = nullptr;

    // Vacío si d no es para esto. Lanza si falta algo o el juego pide algo que no se puede. window: la dice OptiScaler aparte
    // (OptiFgSetWindow).
    static std::optional<VulkanRequest> from(const ffxCreateContextDescHeader& d, HWND window);
};

// Las funciones de la swapchain. false si q no pregunta eso.
bool answerVulkanQuery(ffxQueryDescHeader& q);
