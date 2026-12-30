// Lo que el juego entrega para generar, traducido de FidelityFX.
#pragma once

#include "adapters/d3d12/game_inputs.h"

#include <ffx_api.h>
#include <ffx_framegeneration.h>

// contextFlags: las opciones con que se creó el contexto de generación.
// hudless: la imagen sin interfaz, si se quiere separar; vacía si el juego no la dio en este frame.
InputTextures inputTextures(const ffxDispatchDescFrameGenerationPrepare& d, UINT32 contextFlags, const FfxApiResource& hudless, bool separateUi);
// Escribe los tamaños y formatos en el registro cuando cambian.
void logInputs(const ffxDispatchDescFrameGenerationPrepare& d);
