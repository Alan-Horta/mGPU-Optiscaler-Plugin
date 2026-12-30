// Arma el plugin: el único lugar que sabe qué pieza concreta va en cada puerto.
#pragma once

#include "adapters/dxgi/game_swapchain.h"
#include "application/limit_test.h"
#include "application/status_board.h"
#include "plugin/swapchain_request.h"
#include "plugin/vulkan_request.h"

// Lanza si no hay una segunda GPU con el monitor de la ventana.
ComPtr<GameSwapChain> assembleSwapChain(const SwapChainRequest& request);
std::unique_ptr<VulkanSwapchain> assembleVulkanSwapchain(const VulkanRequest& request);
// Lo que muestra el menú; de la última salida creada.
StatusBoard& statusBoard();
// Cuántos frames generar por cada real: 1 es 2x. Lo cambia el menú y lo lee el hilo que genera.
std::atomic<unsigned>& generatedPerFrame();
// Extrapolar en vez de interpolar: ver Generation. Igual, del menú al hilo que genera.
std::atomic<bool>& lowLatency();
LimitTest& limitTest();
