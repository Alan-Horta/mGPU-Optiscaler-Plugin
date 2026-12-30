#include "adapters/d3d12/game_queue.h"

namespace {

ComPtr<ID3D12Device> deviceOf(ID3D12CommandQueue* queue) {
    ComPtr<ID3D12Device> device;
    HR(queue->GetDevice(IID_PPV_ARGS(&device)));
    return device;
}

}  // namespace

GameQueue::GameQueue(ComPtr<ID3D12Device> device, D3D12_FENCE_FLAGS drawnFlags) : device_(std::move(device)) {
    HR(device_->CreateFence(0, drawnFlags, IID_PPV_ARGS(&drawn_)));
}

void GameQueue::waitDrawn(UINT64 seq) {
    if (completed(drawn_.Get()) >= seq) return;
    HR(drawn_->SetEventOnCompletion(seq, drawnEvent_.get()));
    WaitForSingleObject(drawnEvent_.get(), 1000);
}

D3D12GameQueue::D3D12GameQueue(ID3D12CommandQueue* queue) : GameQueue(deviceOf(queue), D3D12_FENCE_FLAG_NONE), queue_(queue) {}
