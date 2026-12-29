#include "adapters/d3d12/game_inputs.h"

#include "common/log.h"

#include <algorithm>

namespace {

ImageSize sizeOf(ID3D12Resource* r) {
    const auto d = r->GetDesc();
    return {static_cast<UINT>(d.Width), d.Height};
}

ImageSize used(ImageSize texture, ImageSize render) {
    if (!render.width || !render.height) return texture;
    return {std::min(texture.width, render.width), std::min(texture.height, render.height)};
}

bool fits(ID3D12Resource* r, ImageSize max) {
    const auto d = r->GetDesc();
    return d.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE2D && d.SampleDesc.Count == 1 && d.Width <= max.width && d.Height <= max.height;
}

// Los que se copian tal cual a kDepthFormat y kMotionFormat.
// Con stencil son dos planos: el 0 es la profundidad en 32 bits, y es el único que se copia (Requiem).
bool isDepth(DXGI_FORMAT f) {
    return f == DXGI_FORMAT_R32_FLOAT || f == DXGI_FORMAT_R32_TYPELESS || f == DXGI_FORMAT_D32_FLOAT || f == DXGI_FORMAT_R32G8X24_TYPELESS ||
           f == DXGI_FORMAT_D32_FLOAT_S8X24_UINT || f == DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
}
bool isMotion(DXGI_FORMAT f) { return f == DXGI_FORMAT_R16G16_FLOAT || f == DXGI_FORMAT_R16G16_TYPELESS; }

void copyImage(ID3D12GraphicsCommandList* list, ID3D12Resource* to, ID3D12Resource* from, D3D12_RESOURCE_STATES state) {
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

}  // namespace

void GameInputs::reset(ImageSize max) {
    images_ = {};
    index_ = 0;
    max_ = max;
    captured_.reset();
    logged_ = nullptr;
    failed_ = false;
}

const char* GameInputs::problem(const InputTextures& t) const {
    if (failed_) return "no se pudieron crear las copias";
    if (!t.list || !t.depth || !t.motion) return "faltan texturas";
    if (!isDepth(t.depth->GetDesc().Format)) return "formato de profundidad no soportado";
    if (!isMotion(t.motion->GetDesc().Format)) return "formato de vectores no soportado";
    if (!fits(t.depth, max_) || !fits(t.motion, max_)) return "más grandes que la pantalla";
    return nullptr;
}

bool GameInputs::accept(ID3D12Device* device, const InputTextures& t) {
    if (const char* why = problem(t)) {
        if (why != logged_) {
            const auto formatOf = [](ID3D12Resource* r) { return r ? static_cast<int>(r->GetDesc().Format) : 0; };
            logLine("ERROR, sin frames generados, los datos del juego no se usan: %s (DXGI: profundidad %d, vectores %d)", why, formatOf(t.depth), formatOf(t.motion));
        }
        logged_ = why;
        return false;
    }
    if (created()) return true;
    std::array<Image, 3> images;
    try {
        for (Image& i : images) {
            i.depth = createTexture(device, kDepthFormat, max_.width, max_.height, D3D12_RESOURCE_STATE_COMMON);
            i.motion = createTexture(device, kMotionFormat, max_.width, max_.height, D3D12_RESOURCE_STATE_COMMON);
        }
    } catch (const std::exception& e) {
        logLine("ERROR al crear las copias de los datos: %s", e.what());
        failed_ = true;
        return false;
    }
    images_ = std::move(images);
    return true;
}

void GameInputs::record(const InputTextures& t) {
    const Image& i = images_[index_];
    copyImage(t.list, i.depth.Get(), t.depth, t.depthState);
    copyImage(t.list, i.motion.Get(), t.motion, t.motionState);
    captured_ = t.values;
    captured_->image = index_;
    captured_->depth = used(sizeOf(t.depth), t.render);
    captured_->motion = t.motionAtOutput ? sizeOf(t.motion) : used(sizeOf(t.motion), t.render);
}

void GameInputs::markSent(UINT64 seq) {
    images_[index_].busyUntil = seq;
    index_ = (index_ + 1) % images_.size();
}
