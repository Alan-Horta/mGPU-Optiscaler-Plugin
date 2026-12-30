#pragma once

#include "Plugin.h"

// Si en la última evaluación de este hilo dlssg-to-xefg no generó y dejó el frame real en la salida.
// Evaluate no lo dice: devuelve que todo bien.
bool lastWasRepeated();
// Lo último que contó, para el menú. Desde cualquier hilo.
Plugin::Status latestReport();
