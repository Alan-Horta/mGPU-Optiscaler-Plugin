#include "adapters/d3d12_cross_adapter/copy_timer.h"

#include "common/log.h"

#include <exception>

CopyTimer::CopyTimer(ID3D12Device* device, ID3D12CommandQueue* queue, std::size_t places) try {
    D3D12_FEATURE_DATA_D3D12_OPTIONS3 options{};
    if (FAILED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS3, &options, sizeof(options))) || !options.CopyQueueTimestampQueriesSupported) return;
    const D3D12_QUERY_HEAP_DESC qd{D3D12_QUERY_HEAP_TYPE_COPY_QUEUE_TIMESTAMP, static_cast<UINT>(places) * 2, 0};
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width = places * 2 * sizeof(UINT64);
    rd.Height = rd.DepthOrArraySize = rd.MipLevels = 1;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_READBACK;
    HR(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&read_)));
    void* data = nullptr;
    HR(read_->Map(0, nullptr, &data));
    data_ = static_cast<const UINT64*>(data);
    HR(queue->GetTimestampFrequency(&perSecond_));
    HR(device->CreateQueryHeap(&qd, IID_PPV_ARGS(&stamps_)));
} catch (const std::exception& e) {
    // Solo sirve para el registro y la prueba de límite: sin él todo lo demás funciona.
    stamps_.Reset();
    logLine("can't time the copies between GPUs: %s", e.what());
}

void CopyTimer::begin(ID3D12GraphicsCommandList* list, std::size_t place) const {
    if (stamps_) list->EndQuery(stamps_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, static_cast<UINT>(place) * 2);
}

void CopyTimer::end(ID3D12GraphicsCommandList* list, std::size_t place) const {
    if (!stamps_) return;
    const UINT first = static_cast<UINT>(place) * 2;
    list->EndQuery(stamps_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, first + 1);
    list->ResolveQueryData(stamps_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, first, 2, read_.Get(), first * sizeof(UINT64));
}

double CopyTimer::ms(std::size_t place) const {
    if (!stamps_) return 0;
    const UINT64 from = data_[place * 2], to = data_[place * 2 + 1];
    return to > from ? static_cast<double>(to - from) * 1000 / static_cast<double>(perSecond_) : 0;
}
