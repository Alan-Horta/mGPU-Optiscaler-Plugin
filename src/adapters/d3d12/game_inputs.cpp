#include "adapters/d3d12/game_inputs.h"

#include "adapters/d3d12/data_formats.h"

#include "common/log.h"

#include <algorithm>

namespace {

ImageSize used(ImageSize texture, ImageSize render) {
    if (!render.width || !render.height) return texture;
    return {std::min(texture.width, render.width), std::min(texture.height, render.height)};
}

bool fits(const InputImage& i, ImageSize max) { return i.plain && i.size.width <= max.width && i.size.height <= max.height; }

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
    if (!t.list || !t.depth.resource || !t.motion.resource) return "faltan texturas";
    if (!depthFormatOf(t.depth.format)) return "formato de profundidad no soportado";
    if (!motionFormatOf(t.motion.format)) return "formato de vectores no soportado";
    if (!fits(t.depth, max_) || !fits(t.motion, max_)) return "más grandes que la pantalla";
    return nullptr;
}

bool GameInputs::accept(const InputTextures& t) {
    if (const char* why = problem(t)) {
        if (why != logged_) {
            logLine("ERROR, sin frames generados, los datos del juego no se usan: %s (DXGI: profundidad %d, vectores %d)", why, t.depth.format, t.motion.format);
        }
        logged_ = why;
        return false;
    }
    withHudless_ = acceptHudless(t);
    try {
        create(*depthFormatOf(t.depth.format));
        create(*motionFormatOf(t.motion.format));
        created_ = true;
        return true;
    } catch (const std::exception& e) {
        logLine("ERROR al crear las copias de los datos: %s", e.what());
        failed_ = true;
        return false;
    }
}

void GameInputs::create(DataFormat f) {
    for (Image& i : images_) {
        auto& copy = i.data[static_cast<std::size_t>(f)];
        if (!copy) copy = copier_.create(dxgiOf(f), max_);
    }
}

bool GameInputs::acceptHudless(const InputTextures& t) {
    if (!t.values.separateUi || !t.hudless.resource || hudlessFailed_) return false;
    const auto refuse = [&](const char* why) {
        const InputImage& i = t.hudless;
        if (!hudlessLogged_) logLine("ERROR, la imagen sin interfaz no se usa: %s (%ux%u, formato %d)", why, i.size.width, i.size.height, i.format);
        hudlessLogged_ = true;
        return false;
    };
    if (!fits(t.hudless, max_) || t.hudless.size.width != max_.width || t.hudless.size.height != max_.height) return refuse("no mide lo que la pantalla");
    if (family(t.hudless.format) != family(color_)) return refuse("tiene otro formato que la pantalla");
    if (images_[0].hudless) return true;
    // Las tres o ninguna: con solo algunas, la interfaz cambiaría de un frame a otro.
    std::array<ComPtr<ID3D12Resource>, 3> copies;
    try {
        for (auto& copy : copies) copy = copier_.create(color_, max_);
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
    captured_->depthFormat = *depthFormatOf(t.depth.format);
    captured_->motionFormat = *motionFormatOf(t.motion.format);
    captured_->hudless = withHudless_;
    copier_.copy(t.list, depth(*captured_), t.depth);
    copier_.copy(t.list, motion(*captured_), t.motion);
    if (withHudless_) copier_.copy(t.list, hudless(*captured_), t.hudless);
    captured_->depth = used(t.depth.size, t.render);
    captured_->motion = t.motionAtOutput ? t.motion.size : used(t.motion.size, t.render);
}

void GameInputs::markSent(UINT64 seq) {
    images_[index_].busyUntil = seq;
    index_ = (index_ + 1) % images_.size();
}
