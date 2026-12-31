// La DLL de generación de AMD que trae OptiScaler, cargada desde una copia con otro nombre.
#pragma once

#include <ffx_api.h>

struct Fsr3Library {
    PfnFfxCreateContext create = nullptr;
    PfnFfxDestroyContext destroy = nullptr;
    PfnFfxConfigure configure = nullptr;
    PfnFfxQuery query = nullptr;
    PfnFfxDispatch dispatch = nullptr;
};

// La carga la primera vez y ya no la suelta. Lanza, con el motivo en palabras para el usuario, si no se puede. Desde cualquier hilo.
const Fsr3Library& loadFsr3();
