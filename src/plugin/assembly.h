// Arma el plugin: el único lugar que sabe qué pieza concreta va en cada puerto.
#pragma once

#include "adapters/dxgi/game_swapchain.h"
#include "application/limit_test.h"
#include "application/status_board.h"
#include "plugin/generators.h"
#include "plugin/swapchain_request.h"
#include "plugin/vulkan_request.h"

// Lanza si no hay una segunda GPU, o si el monitor está en la del juego y el usuario no activó ese modo.
ComPtr<GameSwapChain> assembleSwapChain(const SwapChainRequest& request);
std::unique_ptr<VulkanSwapchain> assembleVulkanSwapchain(const VulkanRequest& request);
// Lo que muestra el menú; de la última salida creada.
StatusBoard& statusBoard();
// Con el monitor en la GPU del juego los generados tienen que regresar. Solo si el usuario lo activa.
enum class MonitorPlace { Unknown, SecondGpu, GameGpu };
struct GameGpuMonitor {
    std::atomic<bool> allowed = false;  // lo elegido en el menú
    std::atomic<bool> applied = false;  // lo que valía al crear la última salida; antes de la primera, lo guardado
    std::atomic<MonitorPlace> monitor = MonitorPlace::Unknown;  // de la última salida, también si no se pudo crear
};
GameGpuMonitor& gameGpuMonitor();
// Cuántos frames generar por cada real: 1 es 2x. Lo cambia el menú y lo lee el hilo que genera.
std::atomic<unsigned>& generatedPerFrame();
// Extrapolar en vez de interpolar: ver Generation. Igual, del menú al hilo que genera.
std::atomic<bool>& lowLatency();
LimitTest& limitTest();
// Con qué se genera. Igual, del menú al hilo que genera, que cambia uno por otro en marcha.
std::atomic<GeneratorKind>& generatorKind();
// Por qué dejó de funcionar el que se había elegido y se volvió a XeFG; vacío si va bien. chooseGenerator() lo borra.
struct GeneratorProblem {
    GeneratorKind kind = GeneratorKind::Xefg;
    std::string why;
};
GeneratorProblem generatorProblem();
void chooseGenerator(GeneratorKind kind);
// Si el juego debe mandar también su imagen sin interfaz.
bool sendsHudless();
