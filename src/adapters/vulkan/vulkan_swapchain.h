// La swapchain que ve un juego de Vulkan: traduce lo que pide a GameOutput. Su VkSwapchainKHR es la dirección de este objeto.
//
// Dueños: el contexto de ffx. Ella es dueña de las imágenes, y quién las usa va así:
//   vkAcquireNextImageKHR   es del juego en cuanto se señala lo que él pidió: cuando salió hacia la otra GPU el último
//                           frame que la usó (fence del cruce).
//   vkQueuePresentKHR       pasa a la cola que cruza, cuando la GPU del juego termina de dibujarla (fence drawn).
// El juego la puede volver a pedir enseguida: la espera es de su GPU, no de su hilo.
#pragma once

#include "adapters/dxgi/game_output.h"
#include "adapters/vulkan/shared_image.h"
#include "adapters/vulkan/vulkan_game_queue.h"

#include <condition_variable>
#include <deque>
#include <mutex>

class VulkanSwapchain {
public:
    // queue es la de output. client: lo que medía window cuando el juego la pidió, para saber si cambió.
    VulkanSwapchain(std::shared_ptr<const VulkanDevice> vulkan, std::shared_ptr<GameOutput> output, VulkanGameQueue& queue, HWND window, SIZE client,
                    const VkSwapchainCreateInfoKHR& info);
    // El juego ya no usa las imágenes. Lo que les mandó dibujar puede seguir en su GPU: se espera.
    ~VulkanSwapchain();

    const std::shared_ptr<GameOutput>& output() const { return output_; }
    VkSwapchainKHR handle() const { return reinterpret_cast<VkSwapchainKHR>(const_cast<VulkanSwapchain*>(this)); }
    static VulkanSwapchain& from(VkSwapchainKHR handle) { return *reinterpret_cast<VulkanSwapchain*>(handle); }

    // Como las funciones de Vulkan. No lanzan.
    VkResult images(uint32_t* count, VkImage* out) const;
    VkResult acquire(uint64_t timeoutNs, VkSemaphore semaphore, VkFence fence, uint32_t* index);
    VkResult present(VkQueue queue, uint32_t index, uint32_t waitCount, const VkSemaphore* waits);
    void setHdr(const VkHdrMetadataEXT& m);
    uint64_t presents() const { return output_->frames(); }

private:
    struct Image {
        std::unique_ptr<SharedImage> image;
        // Con output_->lock(). Antes de reescribirla: el último frame que la usó salió hacia la otra GPU...
        UINT64 busyUntil = 0;
        UINT64 drawn = 0;  // ...y la GPU del juego terminó este, aunque se haya perdido sin salir
    };
    bool resized() const;

    const std::shared_ptr<GameOutput> output_;
    VulkanGameQueue& queue_;
    const HWND window_;
    const SIZE client_;
    const bool concurrent_;
    PresentMode mode_;
    std::vector<Image> images_;

    std::mutex freeMutex_;
    std::condition_variable freed_;
    std::deque<uint32_t> free_;  // las que no tiene el juego, primero la que lleva más tiempo
};
