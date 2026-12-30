// Los formatos de Vulkan que tienen gemelo en DirectX 12, bit por bit.
#pragma once

#include "adapters/vulkan/vulkan_device.h"

#include <dxgi1_6.h>

#include <optional>

// Lo que puede pedir un juego para su pantalla. Sin sRGB: DirectX 12 no deja crear así las texturas de una pantalla, y a
// Vulkan le sirven igual.
constexpr DXGI_FORMAT screenFormatOf(VkFormat f) {
    switch (f) {
        case VK_FORMAT_B8G8R8A8_UNORM:
        case VK_FORMAT_B8G8R8A8_SRGB: return DXGI_FORMAT_B8G8R8A8_UNORM;
        case VK_FORMAT_R8G8B8A8_UNORM:
        case VK_FORMAT_R8G8B8A8_SRGB:
        case VK_FORMAT_A8B8G8R8_UNORM_PACK32:
        case VK_FORMAT_A8B8G8R8_SRGB_PACK32: return DXGI_FORMAT_R8G8B8A8_UNORM;
        case VK_FORMAT_A2B10G10R10_UNORM_PACK32: return DXGI_FORMAT_R10G10B10A2_UNORM;
        case VK_FORMAT_R16G16B16A16_SFLOAT: return DXGI_FORMAT_R16G16B16A16_FLOAT;
        default: return DXGI_FORMAT_UNKNOWN;
    }
}

constexpr std::optional<DXGI_COLOR_SPACE_TYPE> colorSpaceOf(VkColorSpaceKHR c) {
    switch (c) {
        case VK_COLOR_SPACE_SRGB_NONLINEAR_KHR: return DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709;
        case VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT: return DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709;
        case VK_COLOR_SPACE_HDR10_ST2084_EXT: return DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
        default: return std::nullopt;
    }
}

// Para las copias de los datos y de la imagen sin interfaz (los de data_formats.h y los de la pantalla).
constexpr VkFormat vulkanFormatOf(DXGI_FORMAT f) {
    switch (f) {
        case DXGI_FORMAT_R32_FLOAT: return VK_FORMAT_R32_SFLOAT;
        case DXGI_FORMAT_R16_FLOAT: return VK_FORMAT_R16_SFLOAT;
        case DXGI_FORMAT_R16_UNORM: return VK_FORMAT_R16_UNORM;
        case DXGI_FORMAT_R16G16_FLOAT: return VK_FORMAT_R16G16_SFLOAT;
        case DXGI_FORMAT_R32G32_FLOAT: return VK_FORMAT_R32G32_SFLOAT;
        case DXGI_FORMAT_R16G16B16A16_FLOAT: return VK_FORMAT_R16G16B16A16_SFLOAT;
        case DXGI_FORMAT_B8G8R8A8_UNORM: return VK_FORMAT_B8G8R8A8_UNORM;
        case DXGI_FORMAT_R8G8B8A8_UNORM: return VK_FORMAT_R8G8B8A8_UNORM;
        case DXGI_FORMAT_R10G10B10A2_UNORM: return VK_FORMAT_A2B10G10R10_UNORM_PACK32;
        default: return VK_FORMAT_UNDEFINED;
    }
}
