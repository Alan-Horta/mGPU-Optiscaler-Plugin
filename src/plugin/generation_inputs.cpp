#include "plugin/generation_inputs.h"

#include "adapters/vulkan/vulkan_device.h"
#include "common/log.h"

#include <mutex>

namespace {

struct Inputs {
    UINT32 width = 0, height = 0, flags = 0;
    UINT32 depthFormat = 0, depthWidth = 0, depthHeight = 0;
    UINT32 motionFormat = 0, motionWidth = 0, motionHeight = 0;
    float scaleX = 0, scaleY = 0;
    bool operator==(const Inputs&) const = default;
};

std::mutex inputsMutex;
Inputs lastInputs;
unsigned inputsLogged = 0;

Vector3 vectorOf(const float (&v)[3]) { return {v[0], v[1], v[2]}; }

// OptiScaler avisa COMMON cuando el estado no tiene traducción; AMD hace lo mismo con ese valor.
D3D12_RESOURCE_STATES stateOf(uint32_t s) {
    switch (s) {
        case FFX_API_RESOURCE_STATE_UNORDERED_ACCESS: return D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
        case FFX_API_RESOURCE_STATE_COMPUTE_READ: return D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
        case FFX_API_RESOURCE_STATE_PIXEL_READ: return D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        case FFX_API_RESOURCE_STATE_PIXEL_COMPUTE_READ: return D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE;
        case FFX_API_RESOURCE_STATE_COPY_SRC: return D3D12_RESOURCE_STATE_COPY_SOURCE;
        case FFX_API_RESOURCE_STATE_COPY_DEST: return D3D12_RESOURCE_STATE_COPY_DEST;
        case FFX_API_RESOURCE_STATE_GENERIC_READ: return D3D12_RESOURCE_STATE_GENERIC_READ;
        case FFX_API_RESOURCE_STATE_INDIRECT_ARGUMENT: return D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT;
        case FFX_API_RESOURCE_STATE_RENDER_TARGET: return D3D12_RESOURCE_STATE_RENDER_TARGET;
        default: return D3D12_RESOURCE_STATE_COMMON;
    }
}

// Como OptiScaler los traduce (FSRFG_Vk.cpp, GetFfxState) y él, de AMD.
VkImageLayout layoutOf(uint32_t s) {
    switch (s) {
        case FFX_API_RESOURCE_STATE_COMPUTE_READ:
        case FFX_API_RESOURCE_STATE_PIXEL_READ:
        case FFX_API_RESOURCE_STATE_PIXEL_COMPUTE_READ: return VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        case FFX_API_RESOURCE_STATE_COPY_SRC: return VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        case FFX_API_RESOURCE_STATE_COPY_DEST: return VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        case FFX_API_RESOURCE_STATE_RENDER_TARGET: return VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        default: return VK_IMAGE_LAYOUT_GENERAL;
    }
}

DXGI_FORMAT dxgiFormatOf(uint32_t f) {
    switch (f) {
        case FFX_API_SURFACE_FORMAT_R32_FLOAT: return DXGI_FORMAT_R32_FLOAT;
        case FFX_API_SURFACE_FORMAT_R32_UINT: return DXGI_FORMAT_R24G8_TYPELESS;  // la profundidad de 24 bits: no se puede usar
        case FFX_API_SURFACE_FORMAT_R16_FLOAT: return DXGI_FORMAT_R16_FLOAT;
        case FFX_API_SURFACE_FORMAT_R16_UNORM: return DXGI_FORMAT_R16_UNORM;
        case FFX_API_SURFACE_FORMAT_R16G16_FLOAT: return DXGI_FORMAT_R16G16_FLOAT;
        case FFX_API_SURFACE_FORMAT_R32G32_FLOAT: return DXGI_FORMAT_R32G32_FLOAT;
        case FFX_API_SURFACE_FORMAT_R16G16B16A16_FLOAT: return DXGI_FORMAT_R16G16B16A16_FLOAT;
        case FFX_API_SURFACE_FORMAT_R8G8B8A8_UNORM: return DXGI_FORMAT_R8G8B8A8_UNORM;
        case FFX_API_SURFACE_FORMAT_R8G8B8A8_SRGB: return DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        case FFX_API_SURFACE_FORMAT_B8G8R8A8_UNORM: return DXGI_FORMAT_B8G8R8A8_UNORM;
        case FFX_API_SURFACE_FORMAT_B8G8R8A8_SRGB: return DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
        case FFX_API_SURFACE_FORMAT_R10G10B10A2_UNORM: return DXGI_FORMAT_R10G10B10A2_UNORM;
        default: return DXGI_FORMAT_UNKNOWN;
    }
}

InputImage describe(GameApi api, const FfxApiResource& r) {
    if (api == GameApi::D3D12) return D3D12InputCopier::describe(static_cast<ID3D12Resource*>(r.resource), stateOf(r.state));
    // A una imagen de Vulkan no se le puede preguntar cómo es: vale lo que diga OptiScaler.
    InputImage i;
    if (!r.resource) return i;
    i.resource = r.resource;
    i.format = dxgiFormatOf(r.description.format);
    i.size = {r.description.width, r.description.height};
    i.state = static_cast<UINT>(layoutOf(r.state));
    i.plain = r.description.type == FFX_API_RESOURCE_TYPE_TEXTURE2D;
    i.depth = (r.description.usage & FFX_API_RESOURCE_USAGE_DEPTHTARGET) != 0;
    i.stencil = (r.description.usage & FFX_API_RESOURCE_USAGE_STENCILTARGET) != 0;
    return i;
}

}  // namespace

InputTextures inputTextures(GameApi api, const ffxDispatchDescFrameGenerationPrepare& d, UINT32 contextFlags, const FfxApiResource& hudless, bool separateUi) {
    InputTextures t;
    t.list = d.commandList;
    t.depth = describe(api, d.depth);
    t.motion = describe(api, d.motionVectors);
    if (separateUi) t.hudless = describe(api, hudless);
    t.render = {d.renderSize.width, d.renderSize.height};
    t.motionAtOutput = (contextFlags & FFX_FRAMEGENERATION_ENABLE_DISPLAY_RESOLUTION_MOTION_VECTORS) != 0;
    FrameInputs& v = t.values;
    v.separateUi = separateUi;
    v.motionScaleX = d.motionVectorScale.x;
    v.motionScaleY = d.motionVectorScale.y;
    v.jitterX = d.jitterOffset.x;
    v.jitterY = d.jitterOffset.y;
    v.cameraNear = d.cameraNear;
    v.cameraFar = d.cameraFar;
    v.cameraFov = d.cameraFovAngleVertical;
    v.depthInverted = (contextFlags & FFX_FRAMEGENERATION_ENABLE_DEPTH_INVERTED) != 0;
    v.depthInfinite = (contextFlags & FFX_FRAMEGENERATION_ENABLE_DEPTH_INFINITE) != 0;
    v.motionJittered = (contextFlags & FFX_FRAMEGENERATION_ENABLE_MOTION_VECTORS_JITTER_CANCELLATION) != 0;
    for (const auto* h = d.header.pNext; h; h = h->pNext) {
        if (h->type != FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE_CAMERAINFO) continue;
        const auto& c = *reinterpret_cast<const ffxDispatchDescFrameGenerationPrepareCameraInfo*>(h);
        v.position = vectorOf(c.cameraPosition);
        v.up = vectorOf(c.cameraUp);
        v.right = vectorOf(c.cameraRight);
        v.forward = vectorOf(c.cameraForward);
    }
    return t;
}

void logInputs(const ffxDispatchDescFrameGenerationPrepare& d) {
    const auto& z = d.depth.description;
    const auto& v = d.motionVectors.description;
    const Inputs now{d.renderSize.width, d.renderSize.height, d.flags, z.format, z.width, z.height, v.format, v.width, v.height,
                     d.motionVectorScale.x, d.motionVectorScale.y};
    std::lock_guard lock(inputsMutex);
    if (now == lastInputs || inputsLogged >= 50) return;  // tope: la resolución dinámica cambia sin parar
    lastInputs = now;
    ++inputsLogged;
    logLine("data: render %ux%u, depth %ux%u format %u%s, motion vectors %ux%u format %u%s, scale %.3f x %.3f, flags 0x%X",
            now.width, now.height, now.depthWidth, now.depthHeight, now.depthFormat, d.depth.resource ? "" : " (MISSING)", now.motionWidth,
            now.motionHeight, now.motionFormat, d.motionVectors.resource ? "" : " (MISSING)", now.scaleX, now.scaleY, now.flags);
}
