// Un algoritmo que inventa el frame que va entre dos reales: XeFG, o el que se agregue después.
// Solo graba comandos. No envía, no presenta y no decide tiempos.
#pragma once

#include "adapters/d3d12/output_frames.h"

#include <functional>
#include <memory>

class Interpolator {
public:
    virtual ~Interpolator() = default;

    // Graba en una lista de cómputo. Las imágenes entran y salen en COMMON. Guarda lo que necesite de este
    // frame para el siguiente: al terminar la lista ya no las lee.
    // follows: es el siguiente del último que se le dio. false si no generó; el siguiente puede salir bien.
    // Lanza si ya no puede seguir.
    virtual bool record(ID3D12GraphicsCommandList* list, const FrameImages& images, const FrameInputs& inputs, bool follows) = 0;
};

// Lanza si no puede generar en esa GPU. Puede tardar: se llama en un hilo aparte.
using InterpolatorFactory = std::function<std::unique_ptr<Interpolator>(ID3D12Device* device)>;
