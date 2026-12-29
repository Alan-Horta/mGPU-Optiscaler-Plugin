// La pantalla.
#pragma once

#include <windows.h>

// Cómo pidió el juego que se muestre el frame, tal cual lo pasa a Present.
struct PresentMode {
    UINT sync = 0;
    UINT flags = 0;
};

class Presenter {
public:
    virtual ~Presenter() = default;

    // Espera a que la pantalla acepte otro frame. false si llegó stop.
    virtual bool waitTurn(HANDLE stop) = 0;
    // false si la pantalla se negó porque está cambiando de modo: ese frame se pierde y se sigue. Lanza si falló.
    virtual bool present(const PresentMode& mode) = 0;
    // Espera a que la GPU que presenta termine lo enviado.
    virtual void drain() = 0;
};
