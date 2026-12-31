// Lo que el juego entrega en un frame. C++ puro: las imágenes entran como índices.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

// Frames generados entre dos reales, como mucho: 6x, el tope de dlssg-to-xefg y de OptiScaler.
constexpr unsigned kMaxGenerated = 5;
// Qué imagen de un frame: el real o, de 1 en adelante, las generadas, en el orden en que se muestran.
constexpr unsigned kRealImage = 0;

// Qué inventar con cada frame real.
struct Generation {
    unsigned count = 0;
    // false, interpolar: van entre el real anterior y este, que espera a que salgan.
    // true, extrapolar: van después de este, que sale en cuanto llega. Menos latencia y más errores.
    bool ahead = false;

    // Las imágenes en el orden en que salen: position va de 0 a count.
    unsigned imageAt(unsigned position) const { return ahead ? position : position < count ? position + 1 : kRealImage; }
    bool operator==(const Generation&) const = default;
};

struct ImageSize {
    std::uint32_t width = 0, height = 0;
};

// Cómo viene la profundidad (los R) o los vectores (los que tienen dos canales o más).
enum class DataFormat : std::uint8_t { R32Float, R16Float, R16Unorm, Rg16Float, Rg32Float, Rgba16Float };
constexpr std::size_t kDataFormats = 6;

// Cómo guarda el brillo la imagen del juego: normal, HDR10 o scRGB.
enum class ColorEncoding : std::uint8_t { Srgb, Pq, ScRgb };

struct Vector3 {
    float x = 0, y = 0, z = 0;
};

// Lo que necesita un generador además del color. Las imágenes cruzan a la otra GPU; lo demás son números.
struct FrameInputs {
    std::size_t image = 0;  // cuál de las copias de GameInputs
    ImageSize depth, motion;
    DataFormat depthFormat = DataFormat::R32Float, motionFormat = DataFormat::Rg16Float;
    float motionScaleX = 1, motionScaleY = 1;  // pasa los vectores a pixeles
    float jitterX = 0, jitterY = 0;
    float cameraNear = 0, cameraFar = 0, cameraFov = 0;
    bool depthInverted = false, depthInfinite = false, motionJittered = false;
    ColorEncoding color = ColorEncoding::Srgb;
    // Dejar la interfaz quieta en vez de moverla con la escena. Para eso cruza también la imagen sin ella; hudless es
    // si el juego la dio en este frame.
    bool separateUi = false, hudless = false;
    Vector3 position, up, right, forward;  // cámara; en cero si el juego no la da
};

struct FramePacket {
    std::size_t buffer = 0;             // buffer del juego con el color final
    std::optional<FrameInputs> inputs;  // vacío si el juego no los dio: menús, o generación apagada
};
