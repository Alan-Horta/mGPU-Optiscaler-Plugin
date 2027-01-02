// Qué GPU presenta y cuál genera. Las GPUs se nombran por su LUID.
#pragma once

#include <windows.h>

#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

bool sameLuid(LUID a, LUID b);
// La que tiene conectado el monitor donde está la ventana.
LUID gpuOfMonitor(HWND window);
// La más rápida que no sea esa y que sirva para generar. Lanza si no hay.
LUID otherThan(LUID gpu);
Microsoft::WRL::ComPtr<IDXGIAdapter1> adapterOf(LUID gpu, DXGI_ADAPTER_DESC1& found);
Microsoft::WRL::ComPtr<ID3D12Device> deviceOn(LUID gpu);
