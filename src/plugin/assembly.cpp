#include "plugin/assembly.h"

#include "adapters/d3d12/generation_stage.h"
#include "adapters/d3d12/reflex_queue.h"
#include "adapters/d3d12_cross_adapter/frame_transport.h"
#include "adapters/d3d12_cross_adapter/return_stage.h"
#include "adapters/dxgi/frame_presenter.h"
#include "adapters/dxgi/gpu_choice.h"
#include "adapters/ngx/helix_interpolator.h"
#include "adapters/vulkan/vulkan_input_copier.h"
#include "adapters/xefg/hudless.h"
#include "adapters/xefg/xefg_interpolator.h"
#include "common/clock.h"
#include "common/log.h"

#include <algorithm>

namespace {

std::mutex problemMutex;  // también de cambiar generatorKind()
GeneratorProblem problem;

// XeFG es el que siempre está: si falla otro, se vuelve a él. No se guarda: al abrir el juego se intenta de nuevo.
bool generatorFailed(int which, const std::string& why) {
    const auto kind = static_cast<GeneratorKind>(which);
    if (kind == GeneratorKind::Xefg) return false;
    std::lock_guard lock(problemMutex);
    auto expected = kind;
    if (generatorKind().compare_exchange_strong(expected, GeneratorKind::Xefg)) {
        problem = {kind, why};
        limitTest().clear();  // lo medido era del que falló
        logLine("generator: back to XeFG");
    }
    return true;  // si no era el elegido, el usuario ya había puesto otro: vale lo suyo
}

std::unique_ptr<Interpolator> createGenerator(int which, ID3D12Device* device) {
    switch (static_cast<GeneratorKind>(which)) {
        case GeneratorKind::Fsr3: return createFsr3(device);
        case GeneratorKind::Helix: return createHelix(device);
        default: return createXefg(device);
    }
}

InterpolatorChoice interpolators() {
    return {[] { return static_cast<int>(generatorKind().load()); }, createGenerator, generatorFailed};
}

// generator: la GPU que genera. Si no es la que presenta, los generados regresan.
std::unique_ptr<FramePipeline> assemblePipeline(ID3D12Device* generator, GameQueue& game, const std::vector<ID3D12Resource*>& buffers, const GameInputs& inputs, SecondGpuOutput& output,
                                                std::function<void(unsigned)> onConsumed) {
    DXGI_SWAP_CHAIN_DESC1 d{};
    HR(output.swapchain()->GetDesc1(&d));
    const auto framesOn = [&](ID3D12Device* device) { return std::make_shared<OutputFrames>(device, d.Format, ImageSize{d.Width, d.Height}, FramePipeline::kFrames); };
    const auto frames = framesOn(generator);
    const auto back = generator == output.device() ? nullptr : framesOn(output.device());
    PipelineParts parts;
    parts.transport = std::make_unique<FrameTransport>(game, frames, buffers, inputs, FramePipeline::kSlots, back);
    parts.generator = std::make_unique<GenerationStage>(frames, FramePipeline::kFrames, interpolators());
    if (back) parts.generator = std::make_unique<ReturnStage>(std::move(parts.generator), frames, back, FramePipeline::kFrames);
    parts.presenter = std::make_unique<FramePresenter>(output, back ? back : frames, FramePipeline::kFrames, back != nullptr);
    parts.wanted = [] { return Generation{limitTest().wanted(std::min(generatedPerFrame().load(), infoOf(generatorKind()).maxGenerated)), lowLatency()}; };
    parts.onGenerated = [](unsigned generated, double workMs, double copiesMs) {
        if (!limitTest().observe(generated, workMs, copiesMs)) return;
        const LimitTest::Status s = limitTest().read();
        for (unsigned n = 1; n <= infoOf(generatorKind()).maxGenerated; ++n) logLine("limit at %ux: %.2f ms per real frame, %.0f real fps, limited by %s", n + 1, s.ms[n - 1], s.realFps(n), s.byCopies[n - 1] ? "copies between GPUs" : "the generator");
    };
    parts.everySecond = [](const PipelineSummary& s) { statusBoard().update(s, nowMs()); };
    return std::make_unique<FramePipeline>(std::move(parts), std::move(onConsumed));
}

// Solo para el menú: sin nombre también funciona.
std::string gpuName(IDXGIFactory* factory, LUID gpu) {
    ComPtr<IDXGIFactory4> f;
    ComPtr<IDXGIAdapter1> adapter;
    DXGI_ADAPTER_DESC1 d{};
    if (FAILED(factory->QueryInterface(IID_PPV_ARGS(&f))) || FAILED(f->EnumAdapterByLuid(gpu, IID_PPV_ARGS(&adapter))) || FAILED(adapter->GetDesc1(&d))) return "?";
    char name[3 * std::size(d.Description)]{};
    WideCharToMultiByte(CP_UTF8, 0, d.Description, -1, name, static_cast<int>(sizeof(name)), nullptr, nullptr);
    return name;
}

// Hz del monitor de la ventana; 0 si no se sabe.
unsigned refreshRate(HWND window) {
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info) || !EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode)) return 0;
    return mode.dmDisplayFrequency > 1 ? mode.dmDisplayFrequency : 0;  // 0 y 1 significan "la normal"
}

// Si los generados tienen que regresar. Lanza si hace falta y el usuario no lo activó.
bool mustReturn(LUID monitorGpu, LUID gameGpu) {
    GameGpuMonitor& m = gameGpuMonitor();
    const bool allowed = m.allowed;
    const bool onGame = sameLuid(monitorGpu, gameGpu);
    m.applied = allowed;
    m.monitor = onGame ? MonitorPlace::GameGpu : MonitorPlace::SecondGpu;
    if (onGame && !allowed) {
        throw HrError(DXGI_ERROR_UNSUPPORTED, "the monitor is connected to the GPU the game uses. Connect it to the second GPU, or see Experimental in the plugin's menu");
    }
    return onGame;
}

std::shared_ptr<GameOutput> assembleOutput(IDXGIFactory* factory, std::unique_ptr<GameQueue> game, std::unique_ptr<InputCopier> copier, HWND window,
                                           const DXGI_SWAP_CHAIN_DESC1& desc, const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fullscreen,
                                           std::function<void()> onPresented = {}) {
    const LUID gameGpu = game->device()->GetAdapterLuid();
    const LUID monitorGpu = gpuOfMonitor(window);
    const bool returns = mustReturn(monitorGpu, gameGpu);
    // Con el monitor en la GPU del juego, la salida va en el mismo dispositivo que usa él: otro no vería sus texturas.
    const ComPtr<ID3D12Device> generator = deviceOn(returns ? otherThan(gameGpu) : monitorGpu);
    auto output = std::make_unique<SecondGpuOutput>(factory, returns ? game->device() : generator.Get(), window, desc, fullscreen, std::move(onPresented));
    if (returns) tellReflexItPresents(output->queue());
    const std::string gameName = gpuName(factory, gameGpu), generatorName = gpuName(factory, generator->GetAdapterLuid());
    logLine("mode: %s. The game runs on %s, frames are generated on %s", returns ? "EXPERIMENTAL, the monitor is on the game's GPU and generated frames return" : "the monitor is on the second GPU",
            gameName.c_str(), generatorName.c_str());
    statusBoard().opened(gameName, generatorName, refreshRate(window));
    return std::make_shared<GameOutput>(std::move(game), std::move(copier), std::move(output),
                                        [generator](auto&&... parts) { return assemblePipeline(generator.Get(), std::forward<decltype(parts)>(parts)...); });
}

}  // namespace

StatusBoard& statusBoard() {
    static StatusBoard board;
    return board;
}

GameGpuMonitor& gameGpuMonitor() {
    static GameGpuMonitor monitor;
    return monitor;
}

LimitTest& limitTest() {
    static LimitTest test;
    return test;
}

std::atomic<unsigned>& generatedPerFrame() {
    static std::atomic<unsigned> count = 1;
    return count;
}

std::atomic<GeneratorKind>& generatorKind() {
    static std::atomic<GeneratorKind> kind = GeneratorKind::Xefg;
    return kind;
}

GeneratorProblem generatorProblem() {
    std::lock_guard lock(problemMutex);
    return problem;
}

void chooseGenerator(GeneratorKind kind) {
    std::lock_guard lock(problemMutex);
    problem = {};
    generatorKind() = kind;
    limitTest().clear();  // lo medido era del otro
    logLine("generator: %s", infoOf(kind).name);
}

// Solo XeFG tiene el ajuste para no usarla.
bool sendsHudless() { return generatorKind() == GeneratorKind::Xefg ? wantsHudless() : isHudlessOffered(); }

std::atomic<bool>& lowLatency() {
    static std::atomic<bool> on = false;
    return on;
}

ComPtr<GameSwapChain> assembleSwapChain(const SwapChainRequest& request) {
    auto game = std::make_unique<D3D12GameQueue>(request.gameQueue);
    auto copier = std::make_unique<D3D12InputCopier>(game->device());
    auto output = assembleOutput(request.factory, std::move(game), std::move(copier), request.window, request.desc,
                                 request.fullscreen ? &*request.fullscreen : nullptr);
    ComPtr<GameSwapChain> swapchain;
    swapchain.Attach(new GameSwapChain(std::move(output), request.desc));
    return swapchain;
}

std::unique_ptr<VulkanSwapchain> assembleVulkanSwapchain(const VulkanRequest& request) {
    ComPtr<IDXGIFactory4> factory;
    HR(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)));
    ComPtr<IDXGIAdapter1> adapter;
    HR(factory->EnumAdapterByLuid(request.device->luid(), IID_PPV_ARGS(&adapter)));
    ComPtr<ID3D12Device> device;  // la GPU del juego, por DirectX 12
    HR(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device)));
    auto game = std::make_unique<VulkanGameQueue>(request.device, device, request.game, request.acquire);
    VulkanGameQueue& queue = *game;
    auto copier = std::make_unique<VulkanInputCopier>(request.device, device, request.game.family);
    auto output = assembleOutput(factory.Get(), std::move(game), std::move(copier), request.window, request.desc, nullptr, request.onPresented);
    return std::make_unique<VulkanSwapchain>(request.device, std::move(output), queue, request.window, request.client, request.info);
}
