#include "plugin/generation_inputs.h"
InputTextures inputTexturesNoted(GameApi api, const ffxDispatchDescFrameGenerationPrepare& d, UINT32 flags, const FfxApiResource& hudless, bool separateUi);
#define inputTextures inputTexturesNoted
#include "plugin/exports.cpp"
