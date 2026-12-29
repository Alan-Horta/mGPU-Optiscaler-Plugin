// Lo que el juego entrega en un frame. C++ puro: las imágenes entran como índices.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

// Frames generados entre dos reales, como mucho: 6x, el tope de dlssg-to-xefg y de OptiScaler.
constexpr unsigned kMaxGenerated = 5;
// Qué imagen de un frame: el real o, de 1 en adelante, las generadas que van antes de él, en orden.
constexpr unsigned kRealImage = 0;

struct ImageSize {
    std::uint32_t width = 0, height = 0;
};

struct Vector3 {
    float x = 0, y = 0, z = 0;
};

// Lo que necesita un generador además del color. Las imágenes cruzan a la otra GPU; lo demás son números.
struct FrameInputs {
    std::size_t image = 0;  // cuál de las copias de GameInputs
    ImageSize depth, motion;
    float motionScaleX = 1, motionScaleY = 1;  // pasa los vectores a pixeles
    float jitterX = 0, jitterY = 0;
    float cameraNear = 0, cameraFar = 0, cameraFov = 0;
    bool depthInverted = false, motionJittered = false;
    Vector3 position, up, right, forward;  // cámara; en cero si el juego no la da
};

struct FramePacket {
    std::size_t buffer = 0;             // buffer del juego con el color final
    std::optional<FrameInputs> inputs;  // vacío si el juego no los dio: menús, o generación apagada
};
