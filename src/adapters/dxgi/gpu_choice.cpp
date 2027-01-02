#include "adapters/dxgi/gpu_choice.h"

#include "adapters/d3d12/gpu_work.h"

#include <vector>

bool sameLuid(LUID a, LUID b) { return a.LowPart == b.LowPart && a.HighPart == b.HighPart; }

// Se le pregunta a Windows y no a DXGI: en un juego que pide alto rendimiento, DXGI dice que las pantallas están en esa
// GPU aunque no sea así.
LUID gpuOfMonitor(HWND window) {
    MONITORINFOEXW monitor{};
    monitor.cbSize = sizeof(monitor);
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor)) HR(HRESULT_FROM_WIN32(GetLastError()));

    std::vector<DISPLAYCONFIG_PATH_INFO> paths;
    std::vector<DISPLAYCONFIG_MODE_INFO> modes;
    LONG result = ERROR_INSUFFICIENT_BUFFER;
    // El tamaño puede cambiar entre las dos llamadas si se conecta o apaga una pantalla.
    for (int attempt = 0; attempt < 3 && result == ERROR_INSUFFICIENT_BUFFER; ++attempt) {
        UINT32 pathCount = 0, modeCount = 0;
        HR(HRESULT_FROM_WIN32(GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pathCount, &modeCount)));
        paths.resize(pathCount);
        modes.resize(modeCount);
        result = QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &pathCount, paths.data(), &modeCount, modes.data(), nullptr);
        if (result == ERROR_SUCCESS) paths.resize(pathCount);
    }
    HR(HRESULT_FROM_WIN32(result));

    for (const auto& path : paths) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME name{};
        name.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof(name), path.sourceInfo.adapterId, path.sourceInfo.id};
        if (DisplayConfigGetDeviceInfo(&name.header) == ERROR_SUCCESS && wcscmp(name.viewGdiDeviceName, monitor.szDevice) == 0) {
            return path.sourceInfo.adapterId;
        }
    }
    throw HrError(DXGI_ERROR_NOT_FOUND, "Windows doesn't say which GPU has the window's monitor");
}

ComPtr<IDXGIAdapter1> adapterOf(LUID gpu, DXGI_ADAPTER_DESC1& found) {
    ComPtr<IDXGIFactory4> factory;  // propia: la del juego puede ser anterior a un cambio de monitores
    HR(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)));
    ComPtr<IDXGIAdapter1> adapter;
    HR(factory->EnumAdapterByLuid(gpu, IID_PPV_ARGS(&adapter)));
    HR(adapter->GetDesc1(&found));
    return adapter;
}

ComPtr<ID3D12Device> deviceOn(LUID gpu) {
    DXGI_ADAPTER_DESC1 found{};
    ComPtr<ID3D12Device> device;
    HR(D3D12CreateDevice(adapterOf(gpu, found).Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device)));
    return device;
}

LUID otherThan(LUID gpu) {
    ComPtr<IDXGIFactory6> factory;
    HR(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)));
    ComPtr<IDXGIAdapter1> adapter;
    DXGI_ADAPTER_DESC1 found{};
    for (UINT i = 0; factory->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&adapter)) == S_OK; ++i) {
        HR(adapter->GetDesc1(&found));
        if ((found.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) || sameLuid(found.AdapterLuid, gpu)) continue;
        if (SUCCEEDED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, __uuidof(ID3D12Device), nullptr))) return found.AdapterLuid;
    }
    throw HrError(DXGI_ERROR_UNSUPPORTED, "there is no second GPU that can generate frames");
}
