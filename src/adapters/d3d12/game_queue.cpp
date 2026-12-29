#include "adapters/d3d12/game_queue.h"

GameQueue::GameQueue(ID3D12CommandQueue* queue) : queue_(queue) {
    HR(queue->GetDevice(IID_PPV_ARGS(&device_)));
    HR(device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&drawn_)));
}

void GameQueue::waitDrawn(UINT64 seq) {
    if (completed(drawn_.Get()) >= seq) return;
    HR(drawn_->SetEventOnCompletion(seq, drawnEvent_.get()));
    WaitForSingleObject(drawnEvent_.get(), 1000);
}
