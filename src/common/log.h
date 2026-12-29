#pragma once

// Escribe una línea en mgpu-xefg.log, junto al DLL. No llamar en cada frame.
void logLine(const char* format, ...);
