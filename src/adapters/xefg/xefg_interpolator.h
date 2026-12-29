// XeFG de Intel, por el generador de dlssg-to-xefg (FakeMichau, GPL-3.0), sin swapchain.
#pragma once

#include "adapters/d3d12/interpolator.h"

// Usa la libxess_fg.dll que trae OptiScaler, o la que haya cargado el juego.
std::unique_ptr<Interpolator> createXefg(ID3D12Device* device);
