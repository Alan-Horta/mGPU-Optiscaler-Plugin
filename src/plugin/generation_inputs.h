// Lo que el juego entrega para generar, traducido de FidelityFX.
#pragma once

#include "adapters/d3d12/game_inputs.h"

#include <ffx_api.h>
#include <ffx_framegeneration.h>

InputTextures inputTextures(const ffxDispatchDescFrameGenerationPrepare& d);
// Escribe los tamaños y formatos en el registro cuando cambian.
void logInputs(const ffxDispatchDescFrameGenerationPrepare& d);
