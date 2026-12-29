// Prepara un frame recibido para la pantalla y, si puede, genera el que va antes de él.
//
// Leer un número lanza si la GPU se perdió.
#pragma once

#include "domain/frame_packet.h"

#include <windows.h>

class Generator {
public:
    virtual ~Generator() = default;

    // Trabaja cuando receive() termine con value; al acabar, ready() llega a ese mismo valor.
    // inputs vacío: el frame no trae datos. follows: es el siguiente del último que los trajo.
    // true si habrá un frame generado. No detiene al hilo más que lo que tarda en grabar.
    virtual bool prepare(std::size_t frame, const FrameInputs* inputs, bool follows, std::uint64_t value) = 0;
    virtual std::uint64_t ready() const = 0;
    virtual void notifyWhenReady(std::uint64_t value, HANDLE event) = 0;
    // Espera a que termine lo enviado.
    virtual void drain() = 0;
};
