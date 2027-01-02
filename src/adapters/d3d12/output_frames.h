// Los frames que ya están en la GPU que presenta. Cada uno tiene sus imágenes; quién es su dueño lo
// decide el segundo LatestFrameRing de FramePipeline, con estos fences:
//   received   lo señala la cola de copia al terminar de traerlo. Desde ahí nadie escribe el real: lo pueden leer a la
//              vez la cola de cómputo, para generar, y la que presenta. Por eso se crea para acceso simultáneo.
//   ready      lo señala la cola de cómputo al terminar cada imagen generada (los valores, en signalOf).
//              Con cada señal, esa imagen es de la cola que presenta. Con la última, la de cómputo ya no usa el frame.
//   shown      lo señala la cola que presenta cuando ya no lo lee, y nunca antes de que termine la de cómputo. Desde
//              ahí está libre.
// Las imágenes pasan de una cola a otra en COMMON.
#pragma once

#include "adapters/d3d12/game_inputs.h"
#include "adapters/d3d12/gpu_work.h"

#include <array>
#include <vector>

struct FrameImages {
    ComPtr<ID3D12Resource> real, depth, motion;
    ComPtr<ID3D12Resource> hudless;  // el real sin interfaz; vacía si no se ha pedido o no hubo memoria
    std::array<ComPtr<ID3D12Resource>, kMaxGenerated> generated;  // en el orden en que se muestran
};

class OutputFrames {
public:
    // Cada frame tiene kMaxGenerated valores del fence ready, uno por imagen generada. Al terminar se señala siempre el
    // último: si se generaron menos, cubre los que sobran.
    static std::uint64_t signalOf(std::uint64_t value, unsigned generated) { return (value - 1) * kMaxGenerated + generated; }
    static std::uint64_t lastSignalOf(std::uint64_t value) { return value * kMaxGenerated; }

    OutputFrames(ID3D12Device* device, DXGI_FORMAT format, ImageSize size, std::size_t count);

    // Crea lo que falte para recibir esa profundidad y esos vectores. Solo el hilo que genera, con el
    // frame libre. false si no se pudo: se sigue sin generar.
    // Los datos ocupan la esquina de una textura que solo crece: así no se crea otra en cada cambio de
    // resolución, ni XeFG, que copia la textura entera, mueve de más (0.3 ms si midiera lo que la pantalla).
    bool prepareGeneration(std::size_t frame, const FrameInputs& inputs);
    // Para recibir la imagen sin interfaz, en todos los frames o en ninguno: que unos la tengan y otros no obligaría a
    // XeFG a crearse en cada cambio. Solo el hilo que genera. false: se sigue generando sin ella.
    bool prepareHudless();
    // Igual, para dejar en él hasta `count` imágenes generadas. Devuelve cuántas caben: sin memoria para
    // más sigue habiendo 2x.
    unsigned prepareGenerated(std::size_t frame, unsigned count);

    const FrameImages& operator[](std::size_t i) const { return frames_[i]; }
    std::size_t count() const { return frames_.size(); }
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
    template <class F>
    static bool attempt(F&& create);
    // Lo que falla una vez no se intenta en cada frame.
    bool failed_ = false, hudlessFailed_ = false;
    unsigned fits_ = kMaxGenerated;
};
