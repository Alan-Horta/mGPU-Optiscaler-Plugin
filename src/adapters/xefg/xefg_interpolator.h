// XeFG de Intel, por el generador de dlssg-to-xefg (FakeMichau, GPL-3.0), sin swapchain.
#pragma once

#include "adapters/d3d12/interpolator.h"
#include "adapters/xefg/reduced_unet.h"

#include <atomic>

// Usa la libxess_fg.dll que trae OptiScaler, o la que haya cargado el juego.
std::unique_ptr<Interpolator> createXefg(ID3D12Device* device);

// Para todo el proceso, como los demás ajustes de dlssg-to-xefg. Se puede cambiar en marcha.
std::atomic<NetworkDetail>& networkDetail();
