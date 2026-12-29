#include "plugin/assembly.h"

#include "adapters/d3d12/generation_stage.h"
#include "adapters/d3d12_cross_adapter/frame_transport.h"
#include "adapters/dxgi/frame_presenter.h"
#include "adapters/xefg/xefg_interpolator.h"
#include "common/clock.h"

namespace {

std::unique_ptr<FramePipeline> assemblePipeline(GameQueue& game, const GameBuffers& buffers, const GameInputs& inputs, SecondGpuOutput& output,
                                                std::function<void(unsigned)> onConsumed) {
    DXGI_SWAP_CHAIN_DESC1 d{};
    HR(output.swapchain()->GetDesc1(&d));
    const auto frames = std::make_shared<OutputFrames>(output.device(), d.Format, ImageSize{d.Width, d.Height}, FramePipeline::kFrames);
    PipelineParts parts;
    parts.transport = std::make_unique<FrameTransport>(game, frames, buffers.images(), inputs, FramePipeline::kSlots);
    parts.generator = std::make_unique<GenerationStage>(frames, FramePipeline::kFrames, createXefg);
    parts.presenter = std::make_unique<FramePresenter>(output, frames, FramePipeline::kFrames);
    parts.wanted = [] { return generatedPerFrame().load(); };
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

}  // namespace

StatusBoard& statusBoard() {
    static StatusBoard board;
    return board;
}

std::atomic<unsigned>& generatedPerFrame() {
    static std::atomic<unsigned> count = 1;
    return count;
}

ComPtr<GameSwapChain> assembleSwapChain(const SwapChainRequest& request) {
    auto game = std::make_unique<GameQueue>(request.gameQueue);
    auto output = std::make_unique<SecondGpuOutput>(request.factory, game->device()->GetAdapterLuid(), request.window, request.desc,
                                                    request.fullscreen ? &*request.fullscreen : nullptr);
    statusBoard().opened(gpuName(request.factory, game->device()->GetAdapterLuid()), gpuName(request.factory, output->device()->GetAdapterLuid()));
    ComPtr<GameSwapChain> swapchain;
    swapchain.Attach(new GameSwapChain(std::move(game), std::move(output), request.desc, assemblePipeline));
    return swapchain;
}
