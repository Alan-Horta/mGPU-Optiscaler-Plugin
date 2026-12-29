// Los frames que ya están en la GPU que presenta. Cada uno tiene sus imágenes; quién es su dueño lo
// decide el segundo LatestFrameRing de FramePipeline, con estos fences:
//   received   lo señala la cola de copia al terminar de traerlo. Desde ahí es de la cola de cómputo.
//   ready      lo señala la cola de cómputo al terminar de generar. Desde ahí es de la cola que presenta.
//   shown      lo señala la cola que presenta cuando ya no lo lee. Desde ahí está libre.
// Las imágenes pasan de una cola a otra en COMMON.
#pragma once

#include "adapters/d3d12/game_inputs.h"
#include "adapters/d3d12/gpu_work.h"

#include <vector>

struct FrameImages {
    ComPtr<ID3D12Resource> real, generated, depth, motion;
};

class OutputFrames {
public:
    OutputFrames(ID3D12Device* device, DXGI_FORMAT format, ImageSize size, std::size_t count);

    // Crea lo que falte para generar un frame con datos de esos tamaños. Solo el hilo que genera, con el
    // frame libre. false si no se pudo: se sigue sin generar.
    // Los datos ocupan la esquina de una textura que solo crece: así no se crea otra en cada cambio de
    // resolución, ni XeFG, que copia la textura entera, mueve de más (0.3 ms si midiera lo que la pantalla).
    bool prepareGeneration(std::size_t frame, ImageSize depth, ImageSize motion);

    const FrameImages& operator[](std::size_t i) const { return frames_[i]; }
    ID3D12Device* device() const { return device_.Get(); }
    DXGI_FORMAT format() const { return format_; }
    ImageSize size() const { return size_; }

    ID3D12Fence* received() const { return received_.Get(); }
    ID3D12Fence* ready() const { return ready_.Get(); }
    ID3D12Fence* shown() const { return shown_.Get(); }

private:
    const ComPtr<ID3D12Device> device_;
    const DXGI_FORMAT format_;
    const ImageSize size_;
    std::vector<FrameImages> frames_;
    ComPtr<ID3D12Fence> received_, ready_, shown_;
    bool failed_ = false;
};
