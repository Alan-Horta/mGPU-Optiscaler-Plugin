// Prepara un frame recibido para la pantalla y, si puede, genera los que van antes o después de él.
//
// Leer un número lanza si la GPU se perdió.
#pragma once

#include "domain/frame_packet.h"

#include <windows.h>

class Generator {
public:
    virtual ~Generator() = default;

    // Trabaja cuando receive() termine con value. inputs vacío: el frame no trae datos. follows: es el
    // siguiente del último que los trajo. wanted.count: de 1 a kMaxGenerated.
    // Devuelve lo que habrá: todos o ninguno, y ahead solo si puede adelantarse. No detiene al hilo más que lo que tarda en grabar.
    virtual Generation prepare(std::size_t frame, const FrameInputs* inputs, bool follows, Generation wanted, std::uint64_t value) = 0;
    // Último value cuyo real ya se puede mostrar. La GPU puede seguir leyéndolo para generar.
    virtual std::uint64_t received() const = 0;
    // Último value cuya primera imagen generada está lista, o que terminó sin generar. Las demás pueden seguir en marcha, y mientras tanto la GPU
    // lee todo el frame.
    virtual std::uint64_t ready() const = 0;
    // Último value terminado del todo: desde ahí su frame se puede reutilizar.
    virtual std::uint64_t finished() const = 0;
    // image: de 1 a las que devolvió prepare(), o kRealImage.
    virtual bool isReady(std::uint64_t value, unsigned image) const = 0;
    virtual void notifyWhenReady(std::uint64_t value, unsigned image, HANDLE event) = 0;
    // Avisa cuando finished() llega a value.
    virtual void notifyWhenFinished(std::uint64_t value, HANDLE event) = 0;
    // Cuánto trabajó la GPU en ese frame, ya terminado y sin reutilizar. 0 si no se sabe.
    virtual double workMs(std::size_t frame) const = 0;
    // Cuánto copió esa GPU para llevarse los generados a la que presenta. 0 si presenta ella o no se sabe.
    virtual double returnMs(std::size_t) const { return 0; }
    // Espera a que termine lo enviado.
    virtual void drain() = 0;
};
