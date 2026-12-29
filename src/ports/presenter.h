// La pantalla.
#pragma once

#include "domain/frame_packet.h"

#include <windows.h>

#include <cstddef>
#include <cstdint>

// Cómo pidió el juego que se muestre el frame, tal cual lo pasa a Present.
struct PresentMode {
    UINT sync = 0;
    UINT flags = 0;
};


class Presenter {
public:
    virtual ~Presenter() = default;

    // Espera a que la pantalla acepte otra imagen. false si llegó stop.
    virtual bool waitTurn(HANDLE stop) = 0;
    // image: kRealImage o una generada, ya terminada.
    // false si la pantalla se negó porque está cambiando de modo: esa imagen se pierde y se sigue. Lanza si falló.
    virtual bool present(std::size_t frame, unsigned image, const PresentMode& mode) = 0;
    // Ya no se usarán las imágenes de ese frame: al terminar de leerlas, released() llega a value.
    virtual void release(std::uint64_t value) = 0;
    virtual std::uint64_t released() const = 0;
    // Espera a que la GPU que presenta termine lo enviado.
    virtual void drain() = 0;
};
