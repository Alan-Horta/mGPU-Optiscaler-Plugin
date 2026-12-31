// Frame generation de FSR 3, de AMD, por su interfaz ffx y sin su swapchain.
//
// Solo hace la imagen de en medio: su código reparte el movimiento a la mitad. Usa la DLL que trae OptiScaler.
#pragma once

#include "adapters/d3d12/interpolator.h"

#include <string>

constexpr unsigned kFsr3MaxGenerated = 1;

// Lanza, con el motivo en palabras para el usuario, si no se puede.
std::unique_ptr<Interpolator> createFsr3(ID3D12Device* device);
// La versión del último creado; vacía si no hubo. Desde cualquier hilo.
std::string fsr3Version();
