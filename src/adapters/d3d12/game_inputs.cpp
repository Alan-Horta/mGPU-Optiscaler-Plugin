#include "adapters/d3d12/game_inputs.h"

#include "adapters/d3d12/data_formats.h"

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

// Los que se copian bit a bit entre sí: el mismo tamaño y orden de canales, con o sin tipo.
DXGI_FORMAT family(DXGI_FORMAT f) {
    switch (f) {
        case DXGI_FORMAT_R8G8B8A8_UNORM:
        case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: return DXGI_FORMAT_R8G8B8A8_TYPELESS;
        case DXGI_FORMAT_B8G8R8A8_UNORM:
        case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8A8_TYPELESS;
        case DXGI_FORMAT_R10G10B10A2_UNORM: return DXGI_FORMAT_R10G10B10A2_TYPELESS;
        case DXGI_FORMAT_R16G16B16A16_FLOAT: return DXGI_FORMAT_R16G16B16A16_TYPELESS;
        default: return f;
    }
}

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

void GameInputs::reset(ImageSize max, DXGI_FORMAT color) {
    images_ = {};
    index_ = 0;
    max_ = max;
    color_ = color;
    withHudless_ = hudlessFailed_ = hudlessLogged_ = false;
    captured_.reset();
    logged_ = nullptr;
    created_ = failed_ = false;
}

const char* GameInputs::problem(const InputTextures& t) const {
    if (failed_) return "no se pudieron crear las copias";
    if (!t.list || !t.depth || !t.motion) return "faltan texturas";
    if (!depthFormatOf(t.depth->GetDesc().Format)) return "formato de profundidad no soportado";
    if (!motionFormatOf(t.motion->GetDesc().Format)) return "formato de vectores no soportado";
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
    withHudless_ = acceptHudless(device, t);
    try {
        create(device, *depthFormatOf(t.depth->GetDesc().Format));
        create(device, *motionFormatOf(t.motion->GetDesc().Format));
        created_ = true;
        return true;
    } catch (const std::exception& e) {
        logLine("ERROR al crear las copias de los datos: %s", e.what());
        failed_ = true;
        return false;
    }
}

void GameInputs::create(ID3D12Device* device, DataFormat f) {
    for (Image& i : images_) {
        auto& copy = i.data[static_cast<std::size_t>(f)];
        if (!copy) copy = createTexture(device, dxgiOf(f), max_.width, max_.height, D3D12_RESOURCE_STATE_COMMON);
    }
}

bool GameInputs::acceptHudless(ID3D12Device* device, const InputTextures& t) {
    if (!t.values.separateUi || !t.hudless || hudlessFailed_) return false;
    const auto refuse = [&](const char* why) {
        const auto d = t.hudless->GetDesc();
        if (!hudlessLogged_) logLine("ERROR, la imagen sin interfaz no se usa: %s (%llux%u, formato %d)", why, static_cast<unsigned long long>(d.Width), d.Height, d.Format);
        hudlessLogged_ = true;
        return false;
    };
    const auto d = t.hudless->GetDesc();
    if (!fits(t.hudless, max_) || d.Width != max_.width || d.Height != max_.height) return refuse("no mide lo que la pantalla");
    if (family(d.Format) != family(color_)) return refuse("tiene otro formato que la pantalla");
    if (images_[0].hudless) return true;
    // Las tres o ninguna: con solo algunas, la interfaz cambiaría de un frame a otro.
    std::array<ComPtr<ID3D12Resource>, 3> copies;
    try {
        for (auto& copy : copies) copy = createTexture(device, color_, max_.width, max_.height, D3D12_RESOURCE_STATE_COMMON);
    } catch (const std::exception& e) {
        logLine("ERROR al crear las copias de la imagen sin interfaz: %s", e.what());
        hudlessFailed_ = true;
        return false;
    }
    for (std::size_t i = 0; i < copies.size(); ++i) images_[i].hudless = std::move(copies[i]);
    return true;
}

void GameInputs::record(const InputTextures& t) {
    captured_ = t.values;
    captured_->image = index_;
    captured_->depthFormat = *depthFormatOf(t.depth->GetDesc().Format);
    captured_->motionFormat = *motionFormatOf(t.motion->GetDesc().Format);
    captured_->hudless = withHudless_;
    copyImage(t.list, depth(*captured_), t.depth, t.depthState);
    copyImage(t.list, motion(*captured_), t.motion, t.motionState);
    if (withHudless_) copyImage(t.list, hudless(*captured_), t.hudless, t.hudlessState);
    captured_->depth = used(sizeOf(t.depth), t.render);
    captured_->motion = t.motionAtOutput ? sizeOf(t.motion) : used(sizeOf(t.motion), t.render);
}

void GameInputs::markSent(UINT64 seq) {
    images_[index_].busyUntil = seq;
    index_ = (index_ + 1) % images_.size();
}
