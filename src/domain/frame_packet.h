// Lo que el juego entrega en un frame. C++ puro: las imágenes entran como índices.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

struct ImageSize {
    std::uint32_t width = 0, height = 0;
};

// Lo que necesita un generador además del color.
struct FrameInputs {
    std::size_t image = 0;  // cuál de las copias de GameInputs
    ImageSize depth, motion;
};

struct FramePacket {
    std::size_t buffer = 0;             // buffer del juego con el color final
    std::optional<FrameInputs> inputs;  // vacío si el juego no los dio: menús, o generación apagada
};
