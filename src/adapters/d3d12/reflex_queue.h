// Le dice al driver de NVIDIA que esa cola presenta frame generation, no los frames del juego. Con nuestros Present en la
// GPU del juego, Reflex los confunde y no quita la cola del juego cuando la GPU va al tope: de 75 ms baja a unos 50.
// Sin NVIDIA o sin NVAPI cargada no hace nada.
#pragma once

#include "adapters/d3d12/gpu_work.h"

void tellReflexItPresents(ID3D12CommandQueue* queue);
