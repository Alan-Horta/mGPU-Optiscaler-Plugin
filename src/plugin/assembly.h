// Arma el plugin: el único lugar que sabe qué pieza concreta va en cada puerto.
#pragma once

#include "adapters/dxgi/game_swapchain.h"
#include "application/status_board.h"
#include "plugin/swapchain_request.h"

// Lanza si no hay una segunda GPU con el monitor de la ventana.
ComPtr<GameSwapChain> assembleSwapChain(const SwapChainRequest& request);
// Lo que muestra el menú; de la última salida creada.
StatusBoard& statusBoard();
