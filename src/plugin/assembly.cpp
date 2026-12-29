#include "plugin/assembly.h"

#include "adapters/d3d12_cross_adapter/frame_transport.h"

namespace {

std::unique_ptr<FramePipeline> assemblePipeline(GameQueue& game, const GameBuffers& buffers, const GameInputs& inputs, SecondGpuOutput& output,
                                                std::function<void(unsigned)> onConsumed) {
    auto transport = std::make_unique<FrameTransport>(game, output, buffers.images(), inputs, FramePipeline::kSlots);
    return std::make_unique<FramePipeline>(std::move(transport), output, std::move(onConsumed));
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
