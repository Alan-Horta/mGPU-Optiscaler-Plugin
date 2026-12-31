// Frame generation de HelixSR. Genera a la mitad de la resolución por lado y recupera el detalle del frame real.
#pragma once

#include "adapters/d3d12/interpolator.h"

// Lanza, con el motivo en palabras para el usuario, si no se puede.
std::unique_ptr<Interpolator> createHelix(ID3D12Device* device);
// Hasta cuántos deja el helixsr.ini del usuario; se sabe al crearlo. Desde cualquier hilo.
unsigned helixMaxGenerated();
