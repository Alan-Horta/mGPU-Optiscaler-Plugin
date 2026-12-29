// Hora y esperas precisas. Windows por sí solo despierta con hasta medio milisegundo de error.
#pragma once

#include "common/handle.h"

// Milisegundos, desde un origen cualquiera.
double nowMs();

class PreciseTimer {
public:
    PreciseTimer();
    // Vuelve a la hora pedida, o antes con false si llegó stop, que puede ser nulo. Un hilo a la vez.
    bool waitUntil(double when, HANDLE stop) const;

private:
    Handle timer_;
};
