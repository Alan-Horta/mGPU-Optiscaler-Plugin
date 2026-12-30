// Formatos de profundidad y vectores que cruzan tal cual los da el juego: los que dlssg-to-xefg sabe leer
// (FrameGenerator.cpp, DepthViewFormat y VectorViewFormat).
#pragma once

#include "domain/frame_packet.h"

#include <dxgiformat.h>

#include <optional>

constexpr DXGI_FORMAT dxgiOf(DataFormat f) {
    switch (f) {
        case DataFormat::R16Float: return DXGI_FORMAT_R16_FLOAT;
        case DataFormat::R16Unorm: return DXGI_FORMAT_R16_UNORM;
        case DataFormat::Rg16Float: return DXGI_FORMAT_R16G16_FLOAT;
        case DataFormat::Rg32Float: return DXGI_FORMAT_R32G32_FLOAT;
        case DataFormat::Rgba16Float: return DXGI_FORMAT_R16G16B16A16_FLOAT;
        default: return DXGI_FORMAT_R32_FLOAT;
    }
}

constexpr unsigned bytesPerPixel(DXGI_FORMAT f) {
    switch (f) {
        case DXGI_FORMAT_R16_FLOAT:
        case DXGI_FORMAT_R16_UNORM: return 2;
        case DXGI_FORMAT_R32G32_FLOAT:
        case DXGI_FORMAT_R16G16B16A16_FLOAT: return 8;
        default: return 4;
    }
}

// El formato en que se copia lo que da el juego; vacío si no se puede. D3D12 copia entre formatos de la misma familia.
// Con stencil son dos planos: el 0 es la profundidad en 32 bits, y es el único que se copia (Requiem).
// Los de 24 bits, no: su plano no es un número que XeFG pueda leer sin convertirlo.
constexpr std::optional<DataFormat> depthFormatOf(DXGI_FORMAT f) {
    switch (f) {
        case DXGI_FORMAT_R32_FLOAT:
        case DXGI_FORMAT_R32_TYPELESS:
        case DXGI_FORMAT_D32_FLOAT:
        case DXGI_FORMAT_R32G8X24_TYPELESS:
        case DXGI_FORMAT_D32_FLOAT_S8X24_UINT:
        case DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS: return DataFormat::R32Float;
        case DXGI_FORMAT_R16_FLOAT: return DataFormat::R16Float;  // FFXVI
        case DXGI_FORMAT_D16_UNORM:
        case DXGI_FORMAT_R16_UNORM:
        case DXGI_FORMAT_R16_TYPELESS: return DataFormat::R16Unorm;
        default: return std::nullopt;
    }
}
constexpr std::optional<DataFormat> motionFormatOf(DXGI_FORMAT f) {
    switch (f) {
        case DXGI_FORMAT_R16G16_FLOAT:
        case DXGI_FORMAT_R16G16_TYPELESS: return DataFormat::Rg16Float;
        case DXGI_FORMAT_R32G32_FLOAT:
        case DXGI_FORMAT_R32G32_TYPELESS: return DataFormat::Rg32Float;
        case DXGI_FORMAT_R16G16B16A16_FLOAT:
        case DXGI_FORMAT_R16G16B16A16_TYPELESS: return DataFormat::Rgba16Float;
        default: return std::nullopt;
    }
}
