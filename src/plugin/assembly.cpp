#include "plugin/assembly.h"

#include "adapters/d3d12/generation_stage.h"
#include "adapters/d3d12_cross_adapter/frame_transport.h"
#include "adapters/dxgi/frame_presenter.h"
#include "adapters/xefg/xefg_interpolator.h"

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
    return std::make_unique<FramePipeline>(std::move(parts), std::move(onConsumed));
}

}  // namespace

ComPtr<GameSwapChain> assembleSwapChain(const SwapChainRequest& request) {
    auto game = std::make_unique<GameQueue>(request.gameQueue);
    auto output = std::make_unique<SecondGpuOutput>(request.factory, game->device()->GetAdapterLuid(), request.window, request.desc,
                                                    request.fullscreen ? &*request.fullscreen : nullptr);
    ComPtr<GameSwapChain> swapchain;
    swapchain.Attach(new GameSwapChain(std::move(game), std::move(output), request.desc, assemblePipeline));
    return swapchain;
}
