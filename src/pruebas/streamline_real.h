// Carga el Streamline de un juego (sl.interposer.dll y compañía, que no van en el repo) para que juego.exe cree su
// fábrica y su dispositivo a través de él, como los juegos con DLSS. Sus envolturas son las que ven los overlays.
#pragma once

#include "pruebas/comun.h"

#include <dxgi1_6.h>
#include <sl.h>

#include <cstdio>
#include <stdexcept>
#include <string>

class RealStreamline {
public:
    void start(const std::wstring& folder) {
        dll_ = LoadLibraryW((folder + L"\\sl.interposer.dll").c_str());
        if (!dll_) throw std::runtime_error("no se pudo cargar sl.interposer.dll");
        sl::Preferences p{};
        const wchar_t* folders[] = {folder.c_str()};
        p.pathsToPlugins = folders;
        p.numPathsToPlugins = 1;
        const sl::Feature features[] = {sl::kFeatureReflex};
        p.featuresToLoad = features;
        p.numFeaturesToLoad = 1;
        p.applicationId = 1;
        p.renderAPI = sl::RenderAPI::eD3D12;
        p.flags = sl::PreferenceFlags::eDisableCLStateTracking;  // sin actualizaciones por internet
        const auto r = get<PFun_slInit>("slInit")(p, sl::kSDKVersion);
        std::printf("streamline: slInit -> %d\n", static_cast<int>(r));
        if (r != sl::Result::eOk) throw std::runtime_error("Streamline no arrancó");
    }
    bool on() const { return dll_ != nullptr; }
    HRESULT createFactory(IDXGIFactory4** factory) const { return get<decltype(CreateDXGIFactory2)>("CreateDXGIFactory2")(0, IID_PPV_ARGS(factory)); }
    HRESULT createDevice(IUnknown* adapter, ID3D12Device** device) const {
        const HRESULT hr = get<decltype(D3D12CreateDevice)>("D3D12CreateDevice")(adapter, D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(device));
        if (SUCCEEDED(hr)) get<PFun_slSetD3DDevice>("slSetD3DDevice")(*device);
        return hr;
    }

private:
    template <class F>
    F* get(const char* name) const {
        auto* const f = reinterpret_cast<F*>(reinterpret_cast<void*>(GetProcAddress(dll_, name)));
        if (!f) throw std::runtime_error(std::string("falta ") + name);
        return f;
    }
    HMODULE dll_ = nullptr;
};
