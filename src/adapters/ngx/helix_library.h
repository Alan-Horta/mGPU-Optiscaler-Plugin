// La DLL de generación de HelixSR, de lonewolf0622: la copia que instaló cada quien.
//
// Su licencia no deja modificarla ni repartirla suelta: aquí solo se busca, se carga y se le llama. Nada de HelixSR está en
// este repositorio. Se presenta como nvngx_dlssg.dll, el generador de NVIDIA; las firmas son las de dlssg-to-xefg (Exports.cpp).
#pragma once

#include "NGX.h"

#include <d3d12.h>

struct HelixLibrary {
    NGXResult (*init)(unsigned long long app, const wchar_t* data, ID3D12Device*, uint32_t sdk, const void* info) = nullptr;
    NGXResult (*populate)(NGXParameter*) = nullptr;
    NGXResult (*create)(ID3D12GraphicsCommandList*, uint32_t feature, NGXParameter*, NGXHandle**) = nullptr;
    NGXResult (*evaluate)(ID3D12GraphicsCommandList*, const NGXHandle*, NGXParameter*, void* progress) = nullptr;
    NGXResult (*release)(NGXHandle*) = nullptr;
    NGXResult (*shutdown)(ID3D12Device*) = nullptr;
};

// La carga la primera vez y ya no la suelta. Lanza, con el motivo en palabras para el usuario, si no se puede. Desde cualquier hilo.
const HelixLibrary& loadHelix();
