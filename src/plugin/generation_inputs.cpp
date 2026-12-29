#include "plugin/generation_inputs.h"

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

}  // namespace

void logInputs(const ffxDispatchDescFrameGenerationPrepare& d) {
    const auto& z = d.depth.description;
    const auto& v = d.motionVectors.description;
    const Inputs now{d.renderSize.width, d.renderSize.height, d.flags, z.format, z.width, z.height, v.format, v.width, v.height,
                     d.motionVectorScale.x, d.motionVectorScale.y};
    std::lock_guard lock(inputsMutex);
    if (now == lastInputs || inputsLogged >= 50) return;  // tope: la resolución dinámica cambia sin parar
    lastInputs = now;
    ++inputsLogged;
    logLine("datos: render %ux%u, profundidad %ux%u formato %u%s, vectores %ux%u formato %u%s, escala %.3f x %.3f, opciones 0x%X",
            now.width, now.height, now.depthWidth, now.depthHeight, now.depthFormat, d.depth.resource ? "" : " (FALTA)", now.motionWidth,
            now.motionHeight, now.motionFormat, d.motionVectors.resource ? "" : " (FALTAN)", now.scaleX, now.scaleY, now.flags);
}
