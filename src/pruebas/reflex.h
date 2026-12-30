// Reflex como lo usa un juego, por NVAPI (MIT). OptiScaler se engancha a estas llamadas y de ellas saca su limitador.
#pragma once

#include "pruebas/comun.h"

#pragma warning(push, 0)
#include <nvapi.h>
#pragma warning(pop)

class ReflexGame {
public:
    void start(IUnknown* device, bool boost) {
        device_ = device;
        const HMODULE dll = LoadLibraryW(L"nvapi64.dll");
        const auto query = dll ? reinterpret_cast<void* (*)(NvU32)>(reinterpret_cast<void*>(GetProcAddress(dll, "nvapi_QueryInterface"))) : nullptr;
        if (!query) throw std::runtime_error("no hay NVAPI");
        // Los números son los de nvapi_interface.h.
        const auto initialize = reinterpret_cast<decltype(&NvAPI_Initialize)>(query(0x0150e828));
        const auto setMode = reinterpret_cast<decltype(&NvAPI_D3D_SetSleepMode)>(query(0xac1ca9e0));
        sleep_ = reinterpret_cast<decltype(sleep_)>(query(0x852cd1d2));
        mark_ = reinterpret_cast<decltype(mark_)>(query(0xd9984c05));
        if (!initialize || !setMode || !sleep_ || !mark_ || initialize() != NVAPI_OK) throw std::runtime_error("NVAPI no arrancó");
        NV_SET_SLEEP_MODE_PARAMS p{};
        p.version = NV_SET_SLEEP_MODE_PARAMS_VER;
        p.bLowLatencyMode = true;
        p.bLowLatencyBoost = boost;  // "On + Boost" en los juegos
        p.bUseMarkersToOptimize = true;
        if (setMode(device, &p) != NVAPI_OK) throw std::runtime_error("Reflex no se pudo configurar");
    }
    bool active() const { return device_ != nullptr; }
    void sleep() {
        if (active()) sleep_(device_);
    }
    void mark(NV_LATENCY_MARKER_TYPE type, UINT64 frame) {
        if (!active()) return;
        NV_LATENCY_MARKER_PARAMS p{};
        p.version = NV_LATENCY_MARKER_PARAMS_VER;
        p.frameID = frame;
        p.markerType = type;
        mark_(device_, &p);
    }

private:
    IUnknown* device_ = nullptr;  // de DirectX 11 o 12
    decltype(&NvAPI_D3D_Sleep) sleep_ = nullptr;
    decltype(&NvAPI_D3D_SetLatencyMarker) mark_ = nullptr;
};
