#include "adapters/d3d12/input_copier.h"

InputImage D3D12InputCopier::describe(ID3D12Resource* image, D3D12_RESOURCE_STATES state) {
    if (!image) return {};
    const auto d = image->GetDesc();
    InputImage i;
    i.resource = image;
    i.format = d.Format;
    i.size = {static_cast<UINT>(d.Width), d.Height};
    i.state = static_cast<UINT>(state);
    i.plain = d.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE2D && d.SampleDesc.Count == 1;
    return i;
}

void D3D12InputCopier::copy(void* gameList, ID3D12Resource* to, const InputImage& image) {
    auto* const list = static_cast<ID3D12GraphicsCommandList*>(gameList);
    auto* const from = static_cast<ID3D12Resource*>(image.resource);
    const auto state = static_cast<D3D12_RESOURCE_STATES>(image.state);
    const bool readable = (state & D3D12_RESOURCE_STATE_COPY_SOURCE) != 0;
    D3D12_RESOURCE_BARRIER before[] = {transition(to, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_DEST),
                                       transition(from, state, D3D12_RESOURCE_STATE_COPY_SOURCE)};
    before[1].Transition.Subresource = 0;  // el stencil puede estar en otro estado
    list->ResourceBarrier(readable ? 1 : 2, before);
    copyRegion(list, to, from, nullptr);
    D3D12_RESOURCE_BARRIER after[] = {transition(to, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_COMMON),
                                      transition(from, D3D12_RESOURCE_STATE_COPY_SOURCE, state)};
    after[1].Transition.Subresource = 0;
    list->ResourceBarrier(readable ? 1 : 2, after);
}
