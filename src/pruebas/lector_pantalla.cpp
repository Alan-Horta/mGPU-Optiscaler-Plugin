// Lee de la pantalla el número que pinta juego.exe --latencia y anota cuándo se vio cada uno por primera vez.
//   lector_pantalla.exe <salida.csv> <segundos como mucho>
// Termina antes si el juego se cierra. Aparte del juego, para medir igual presente quien presente. Usa la duplicación de escritorio de Windows: la hora es
// la que Windows da a esa imagen, no la de los píxeles del monitor.

#include "pruebas/codigo_de_frame.h"
#include "pruebas/comun.h"

#include <d3d11.h>
#include <dxgi1_5.h>

#include <cstdint>
#include <cstring>
#include <iterator>
#include <optional>
#include <vector>

namespace {

constexpr UINT kWidth = FrameCode::kBits * FrameCode::kBlock, kHeight = 2 * FrameCode::kBlock;

// De 0 a 1; solo distingue blanco, negro y lo de en medio.
double bright(const std::uint8_t* p, DXGI_FORMAT f) {
    if (f == DXGI_FORMAT_R16G16B16A16_FLOAT) {
        std::uint16_t half = 0;
        std::memcpy(&half, p + 2, 2);
        // 1.0 es 0x3C00; en HDR el blanco puede pasar de ahí.
        return half >= 0x3B00 ? 1.0 : half < 0x2000 ? 0.0 : 0.5;
    }
    if (f == DXGI_FORMAT_R10G10B10A2_UNORM) {
        std::uint32_t v = 0;
        std::memcpy(&v, p, 4);
        return ((v >> 10) & 1023) / 1023.0;
    }
    return p[1] / 255.0;
}

std::optional<unsigned> read(const D3D11_MAPPED_SUBRESOURCE& m, DXGI_FORMAT f) {
    const UINT bytes = f == DXGI_FORMAT_R16G16B16A16_FLOAT ? 8 : 4;
    const auto at = [&](unsigned bit, unsigned row) {
        const UINT x = bit * FrameCode::kBlock + FrameCode::kBlock / 2, y = row * FrameCode::kBlock + FrameCode::kBlock / 2;
        return bright(static_cast<const std::uint8_t*>(m.pData) + std::size_t{y} * m.RowPitch + std::size_t{x} * bytes, f);
    };
    unsigned code = 0;
    for (unsigned i = 0; i < FrameCode::kBits; ++i) {
        const double one = at(i, 0), zero = at(i, 1);
        if (one > 0.97 && zero < 0.03) code |= 1u << i;
        else if (!(zero > 0.97 && one < 0.03)) return std::nullopt;
    }
    return code;
}

struct Pending {
    ComPtr<ID3D11Texture2D> copy;
    LONGLONG shownAt = 0;
};

int run(const wchar_t* path, double seconds) {
    ComPtr<IDXGIFactory1> factory;
    HR(CreateDXGIFactory1(IID_PPV_ARGS(&factory)));
    ComPtr<IDXGIAdapter1> adapter;
    ComPtr<IDXGIOutput> output;
    for (UINT i = 0; !output && factory->EnumAdapters1(i, &adapter) == S_OK; ++i) adapter->EnumOutputs(0, &output);
    if (!output) throw std::runtime_error("no hay pantalla");
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    HR(D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context));
    ComPtr<IDXGIOutput5> screen;
    HR(output.As(&screen));
    ComPtr<IDXGIOutputDuplication> duplication;
    const auto open = [&] {
        const DXGI_FORMAT formats[] = {DXGI_FORMAT_R10G10B10A2_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_R16G16B16A16_FLOAT};
        duplication.Reset();
        HR(screen->DuplicateOutput1(device.Get(), 0, static_cast<UINT>(std::size(formats)), formats, &duplication));
    };
    open();

    LARGE_INTEGER frequency, now;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&now);
    const LONGLONG end = now.QuadPart + static_cast<LONGLONG>(seconds * static_cast<double>(frequency.QuadPart));
    std::vector<Pending> ring(4);  // se lee tres imágenes después, para no esperar a la GPU
    std::vector<std::pair<unsigned, LONGLONG>> seen;
    std::size_t turn = 0;
    unsigned images = 0, missed = 0, unreadable = 0;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    while (now.QuadPart < end) {
        QueryPerformanceCounter(&now);
        DXGI_OUTDUPL_FRAME_INFO info{};
        ComPtr<IDXGIResource> resource;
        // El juego se cerró.
        if (!seen.empty() && now.QuadPart - seen.back().second > frequency.QuadPart) break;
        const HRESULT hr = duplication->AcquireNextFrame(100, &info, &resource);
        if (hr == DXGI_ERROR_WAIT_TIMEOUT) continue;
        if (hr == DXGI_ERROR_ACCESS_LOST) {
            open();
            continue;
        }
        HR(hr);
        if (info.LastPresentTime.QuadPart) {  // en cero solo se movió el ratón
            ++images;
            missed += info.AccumulatedFrames > 1 ? info.AccumulatedFrames - 1 : 0;
            ComPtr<ID3D11Texture2D> desktop;
            HR(resource.As(&desktop));
            D3D11_TEXTURE2D_DESC d{};
            desktop->GetDesc(&d);
            if (d.Format != format) {
                format = d.Format;
                std::printf("pantalla de %ux%u, formato %d\n", d.Width, d.Height, static_cast<int>(format));
                d.Width = kWidth;
                d.Height = kHeight;
                d.Usage = D3D11_USAGE_STAGING;
                d.BindFlags = d.MiscFlags = 0;
                d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
                for (Pending& p : ring) {
                    p.shownAt = 0;
                    HR(device->CreateTexture2D(&d, nullptr, p.copy.ReleaseAndGetAddressOf()));
                }
            }
            Pending& p = ring[turn++ % ring.size()];
            constexpr RECT a = FrameCode::area();
            const D3D11_BOX box{static_cast<UINT>(a.left), static_cast<UINT>(a.top), 0, static_cast<UINT>(a.right), static_cast<UINT>(a.bottom), 1};
            context->CopySubresourceRegion(p.copy.Get(), 0, 0, 0, 0, desktop.Get(), 0, &box);
            context->Flush();
            p.shownAt = info.LastPresentTime.QuadPart;
            if (Pending& oldest = ring[turn % ring.size()]; oldest.shownAt) {
                D3D11_MAPPED_SUBRESOURCE m{};
                HR(context->Map(oldest.copy.Get(), 0, D3D11_MAP_READ, 0, &m));
                const auto code = read(m, format);
                context->Unmap(oldest.copy.Get(), 0);
                if (!code) ++unreadable;
                else if (seen.empty() || seen.back().first != *code) seen.emplace_back(*code, oldest.shownAt);
            }
        }
        HR(duplication->ReleaseFrame());
    }
    FILE* file = nullptr;
    if (_wfopen_s(&file, path, L"w") || !file) throw std::runtime_error("no se pudo escribir el CSV");
    std::fprintf(file, "frame,ms\n");
    for (const auto& [code, at] : seen) std::fprintf(file, "%u,%.4f\n", code, static_cast<double>(at) * 1000 / static_cast<double>(frequency.QuadPart));
    std::fclose(file);
    std::printf("%u imágenes, %u sin ver, %u sin número claro, %zu frames reales\n", images, missed, unreadable, seen.size());
    return 0;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) return std::printf("lector_pantalla.exe <salida.csv> <segundos>\n"), 2;
    // Sin esto, con la escala de Windows las coordenadas no son píxeles y DuplicateOutput1 falla.
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    try {
        return run(argv[1], std::wcstod(argv[2], nullptr));
    } catch (const std::exception& e) {
        std::printf("ERROR: %s\n", e.what());
        return 1;
    }
}
