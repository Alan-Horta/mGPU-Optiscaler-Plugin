// Copias de la profundidad, los vectores y, si se usa, la imagen sin interfaz del juego, en su GPU. Hacen falta porque los originales
// solo valen durante el Present, y el cruce a la otra GPU termina después.
//
// Una copia es de la cola del juego hasta el Present; desde ahí, de la cola de copia, hasta que el
// transporte saca el frame busyUntil. La cola del juego espera a eso antes de volver a escribirla.
#pragma once

#include "adapters/d3d12/gpu_work.h"
#include "domain/frame_packet.h"

#include <array>
#include <optional>
#include <utility>

// Los originales, sus datos y la lista del juego donde grabar la copia.
struct InputTextures {
    ID3D12GraphicsCommandList* list = nullptr;
    ID3D12Resource* depth = nullptr;
    ID3D12Resource* motion = nullptr;
    ID3D12Resource* hudless = nullptr;  // solo si values.separateUi; puede faltar
    D3D12_RESOURCE_STATES depthState = D3D12_RESOURCE_STATE_COMMON, motionState = D3D12_RESOURCE_STATE_COMMON,
                          hudlessState = D3D12_RESOURCE_STATE_COMMON;
    ImageSize render;    // la parte que el juego dibujó de verdad; en cero es toda la textura
    bool motionAtOutput = false;  // los vectores vienen al tamaño de la pantalla, no al de render
    FrameInputs values;  // los números; los tamaños los pone record()
};

class GameInputs {
public:
    // Olvida las copias. La GPU del juego y la cola de copia ya no las usan. El máximo es el tamaño de
    // la pantalla: así la resolución dinámica no obliga a crear texturas a media partida. color: el formato de la pantalla.
    void reset(ImageSize max, DXGI_FORMAT color);
    bool created() const { return created_; }

    // false si no se pueden usar; el motivo queda en el registro. Crea las copias la primera vez que llega cada formato.
    // Sin la imagen sin interfaz sí se puede seguir: eso no lo decide.
    bool accept(ID3D12Device* device, const InputTextures& t);
    // Frame que tiene que salir antes de grabar; 0 si está libre.
    UINT64 busyUntil() const { return images_[index_].busyUntil; }
    // Deja los originales en el estado en que llegaron.
    void record(const InputTextures& t);

    // Lo grabado desde la última vez, para el frame que se presenta.
    std::optional<FrameInputs> take() { return std::exchange(captured_, std::nullopt); }
    // Lo tomado salió con el frame seq: la siguiente captura usa otra copia.
    void markSent(UINT64 seq);

    ID3D12Resource* depth(const FrameInputs& in) const { return data(in.depthFormat, in.image); }
    ID3D12Resource* motion(const FrameInputs& in) const { return data(in.motionFormat, in.image); }
    ID3D12Resource* hudless(const FrameInputs& in) const { return images_[in.image].hudless.Get(); }
    ImageSize max() const { return max_; }

private:
    // Una por formato, creada al llegar: si el juego cambia de formato, la anterior puede estar cruzando todavía.
    struct Image {
        std::array<ComPtr<ID3D12Resource>, kDataFormats> data;
        ComPtr<ID3D12Resource> hudless;
        UINT64 busyUntil = 0;
    };
    ID3D12Resource* data(DataFormat f, std::size_t i) const { return images_[i].data[static_cast<std::size_t>(f)].Get(); }
    void create(ID3D12Device* device, DataFormat f);
    const char* problem(const InputTextures& t) const;
    // Tiene copia donde dejar la imagen sin interfaz de t. La crea la primera vez.
    bool acceptHudless(ID3D12Device* device, const InputTextures& t);

    std::array<Image, 3> images_;
    std::size_t index_ = 0;
    ImageSize max_;
    DXGI_FORMAT color_ = DXGI_FORMAT_UNKNOWN;
    bool withHudless_ = false;    // lo que acceptHudless dijo de la que sigue
    bool hudlessFailed_ = false;  // no hubo memoria: no se intenta en cada frame
    bool hudlessLogged_ = false;  // ya se escribió por qué se rechazó una; las que siguen pueden servir
    std::optional<FrameInputs> captured_;
    const char* logged_ = nullptr;  // último motivo escrito
    bool created_ = false;
    bool failed_ = false;           // no se pudieron crear: se sigue sin datos
};
