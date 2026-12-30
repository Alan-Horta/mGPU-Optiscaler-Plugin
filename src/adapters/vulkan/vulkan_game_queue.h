// La cola de un juego de Vulkan. El fence drawn() es de DirectX 12 y lo señala Vulkan, que lo importa como semáforo: la
// cola que cruza los frames lo espera como el de un juego de DirectX 12, sin ninguna cola en medio.
//
// Aquí se usan dos colas: la del juego, solo mientras él nos llama con ella (así manda Vulkan), y acquire, que nadie más usa.
// Se llama con GameOutput::lock().
#pragma once

#include "adapters/d3d12/game_queue.h"
#include "adapters/vulkan/vulkan_device.h"

#include <array>
#include <functional>
#include <memory>
#include <vector>

struct VulkanQueue {
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t family = 0;
};

class VulkanGameQueue final : public GameQueue {
public:
    // device: la GPU del juego en DirectX 12.
    VulkanGameQueue(std::shared_ptr<const VulkanDevice> vulkan, ComPtr<ID3D12Device> device, VulkanQueue game, VulkanQueue acquire);
    ~VulkanGameQueue() override;

    // Lo que sigue es el Present del juego: image queda en PRESENT_SRC, en queue, cuando se señalen waits.
    // El markDrawn() siguiente las espera, le pasa la imagen a DirectX 12 y señala drawn().
    void presenting(VkQueue queue, VkImage image, uint32_t count, const VkSemaphore* waits);
    // Un Present que no se va a mostrar: solo consume los semáforos, que el juego va a reusar.
    void skip(VkQueue queue, uint32_t count, const VkSemaphore* waits);
    // Señala semaphore y fence cuando terminen las esperas que pida holds, que las pide con waitFor().
    void whenFree(VkSemaphore semaphore, VkFence fence, const std::function<void()>& holds);

    void markDrawn(UINT64 seq) override;
    void drain() override;
    // Fuera de whenFree() detiene la cola del juego: solo dentro de una llamada suya con ella.
    void waitFor(ID3D12Fence* fence, UINT64 value) override;

    const VulkanQueue& game() const { return game_; }

private:
    struct Point {
        VkSemaphore semaphore;
        UINT64 value;  // los binarios no lo usan
    };
    struct Imported {
        ComPtr<ID3D12Fence> fence;
        VkSemaphore semaphore;
    };
    struct List {
        VkCommandBuffer commands = VK_NULL_HANDLE;
        UINT64 usedBy = 0;  // frame; se puede reescribir cuando drawn() llega a él
    };
    VkSemaphore import(ID3D12Fence* fence);
    void submit(VkQueue queue, const std::vector<Point>& waits, VkCommandBuffer list, const std::vector<Point>& signals, VkFence fence = VK_NULL_HANDLE);
    VkCommandBuffer handOver(VkImage image, UINT64 seq);
    void release();

    const std::shared_ptr<const VulkanDevice> vulkan_;
    const VulkanQueue game_, acquire_;
    std::vector<Imported> imported_;  // drawn() y el fence del cruce
    VkSemaphore drawnInVulkan_ = VK_NULL_HANDLE;
    VkCommandPool pool_ = VK_NULL_HANDLE;
    std::array<List, 8> lists_;  // más que los frames que el juego puede adelantarse a su GPU
    VkQueue presentQueue_ = VK_NULL_HANDLE;
    VkImage presentImage_ = VK_NULL_HANDLE;
    std::vector<Point> presentWaits_;
    std::vector<Point>* holds_ = nullptr;  // dentro de whenFree()
    UINT64 lastDrawn_ = 0;
};
