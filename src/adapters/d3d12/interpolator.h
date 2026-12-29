// Un algoritmo que inventa los frames que van entre dos reales: XeFG, o el que se agregue después.
// Solo graba comandos. No envía, no presenta y no decide tiempos.
#pragma once

#include "adapters/d3d12/output_frames.h"

#include <functional>
#include <memory>

class Interpolator {
public:
    virtual ~Interpolator() = default;

    // Graba images.generated[index], de las `count` que van antes de este frame. Se llama con todas, en orden, cada
    // una en su lista de cómputo. Las imágenes entran y salen en COMMON. Guarda lo que necesite de este frame
    // para el siguiente: al terminar la última lista ya no las lee.
    // follows: es el siguiente del último que se le dio. Lanza si ya no puede seguir.
    virtual void record(ID3D12GraphicsCommandList* list, const FrameImages& images, const FrameInputs& inputs, bool follows, unsigned index,
                        unsigned count) = 0;
    // Tras grabar la última: si las generó todas. Si no, el siguiente frame puede salir bien.
    virtual bool succeeded() const = 0;
};

// Lanza si no puede generar en esa GPU. Puede tardar: se llama en un hilo aparte.
using InterpolatorFactory = std::function<std::unique_ptr<Interpolator>(ID3D12Device* device)>;
