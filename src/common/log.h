#pragma once

// Escribe una línea en mgpu-xefg.log, junto al DLL. No llamar en cada frame.
// El de la vez anterior queda en mgpu-xefg.anterior.log: tras un cierre, lo normal es volver a abrir el juego.
void logLine(const char* format, ...);
