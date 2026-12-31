// La escena difícil: Low latency de hoy contra la pasada, por tipo de cosa y por camino de cámara.
// dificil.exe <calidad|foto|tiempo|camara> [caminos, p. ej. 0123] [opciones de la escena]
#include "adapters/d3d12/data_formats.h"
#include "adapters/d3d12/generation_stage.h"
#include "adapters/xefg/hudless.h"
#include "adapters/xefg/xefg_interpolator.h"
#include "common/clock.h"
#include <d3dcompiler.h>
#include <dxgi1_6.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <thread>
#include "Plugin.h"
#define main main_xefg
#define private public
#include "escena_dificil.cpp"
#undef private
#undef main
namespace {
constexpr ImageSize kIn{1720, 720};
constexpr auto kRead = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
constexpr auto kWrite = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
#include "mover3.h"

const char* const kPaths[] = {"girar", "frenar", "de lado", "caminar", "quieta"};
const char* const kWhat[] = {"cielo", "pared", "piso", "columnas", "rejas", "personaje", "arma", "orilla", "humo", "interfaz"};
struct Score {
    double sum[21]{}, n[21]{}, blocks = 0, bad = 0;
    double db(int k) const { return n[k] == 0 ? 0 : -10 * std::log10(std::max(sum[k] / (n[k] * 3), 1e-9)); }
};
// 0-9 por tipo, 10-19 lo mismo recién destapado, 20 todo.
void add(Score& s, const Image& got, const Image& truth, const Image& ids) {
    std::vector<float> block((kOut.width / 16) * (kOut.height / 16));
    for (UINT y = 0; y < kOut.height; ++y)
        for (UINT x = 0; x < kOut.width; ++x) {
            const std::size_t i = (std::size_t{y} * kOut.width + x) * 3;
            double e = 0;
            for (int c = 0; c < 3; ++c) e += (got.rgb[i + c] - truth.rgb[i + c]) * (got.rgb[i + c] - truth.rgb[i + c]);
            const int code = static_cast<int>(ids.rgb[i] * 1023 / 16 + 0.5f), k = code / 2 + (code & 1 ? 10 : 0);
            s.sum[k] += e, ++s.n[k], s.sum[20] += e, ++s.n[20];
            block[(y / 16) * (kOut.width / 16) + x / 16] += static_cast<float>(e);
        }
    for (float e : block) ++s.blocks, s.bad += std::sqrt(e / (256 * 3)) > 0.06;
}
void show(const char* name, const Score& s) {
    std::printf("%-22s todo %5.1f  manchas %5.2f%%  destapado", name, s.db(20), 100 * s.bad / s.blocks);
    double a = 0, b = 0;
    for (int k = 10; k < 17; ++k) a += s.sum[k], b += s.n[k];
    std::printf(" %5.1f |", b == 0 ? 0 : -10 * std::log10(std::max(a / (b * 3), 1e-9)));
    for (int k = 0; k < 10; ++k) std::printf(" %5.1f", s.db(k));
    std::printf("\n");
}
struct Way {
    std::string name;
    unsigned mode;
};
std::vector<Way> gWays;
bool gMap = false;
float gFrom = 0, gStep = 0;  // para mirar otros momentos: XeFG no sirve de comparación ahí
int gCrop[4] = {0, 0, kOut.width, kOut.height};
void saveBmp(const std::string& path, const std::vector<const Image*>& images, int x0, int y0, int w, int h) {
    const int W = w, H = (h + 8) * static_cast<int>(images.size()) - 8, row = (W * 3 + 3) & ~3;
    std::vector<unsigned char> px(static_cast<std::size_t>(row) * H, 0);
    for (std::size_t k = 0; k < images.size(); ++k)
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                for (int c = 0; c < 3; ++c)
                    px[static_cast<std::size_t>(row) * (H - 1 - (static_cast<int>(k) * (h + 8) + y)) + x * 3 + 2 - c] =
                        static_cast<unsigned char>(std::clamp(images[k]->rgb[(static_cast<std::size_t>(y0 + y) * kOut.width + x0 + x) * 3 + c], 0.f, 1.f) * 255 + 0.5f);
    BITMAPFILEHEADER fh{0x4D42, static_cast<DWORD>(54 + px.size()), 0, 0, 54};
    BITMAPINFOHEADER ih{40, W, H, 1, 24};
    FILE* f = nullptr;
    fopen_s(&f, path.c_str(), "wb");
    fwrite(&fh, 1, 14, f), fwrite(&ih, 1, 40, f), fwrite(px.data(), 1, px.size(), f);
    fclose(f);
}
Image idsAt(Bench& b, float when, float since, float speed, float ui) {
    const unsigned keep = gFlags;
    gFlags |= 1024, gSince = since;
    Image i = b.truth(when, speed, kIn, ui);
    gFlags = keep;
    return i;
}
void path(Bench& b, Mover3& m, unsigned which, float speed, float ui, bool photo, bool split) {
    gPath = which;
    m.forget();
    unsigned all = 0;
    for (const Way& w : gWays) all |= w.mode;
    std::vector<Score> s(gWays.size() + 2);
    const int last = which == 1 ? 14 : 13;
    for (int n = 0; n <= last; ++n) {
        const float t = static_cast<float>(n);
        const bool made = b.step(t, speed, kIn, n > 0, {3, true}, nullptr, ui);
        m.jitter = [t](float& x, float& y) { jitterOf(t, x, y); };
        m.newReal(all | (split ? 8 : 0));
        if (n < last - 1) continue;
        if (!made) std::printf("   no generó en %d\n", n);
        const Image real = b.real();
        for (unsigned image : {2u, 3u}) {
            const float f = gStep > 0 ? (image - 2) * gStep + gFrom : image / 4.f;
            const Image truth = b.truth(t + f, speed, kIn, ui), ids = idsAt(b, t + f, t, speed, ui), x = b.generated(image);
            add(s[0], real, truth, ids), add(s[1], x, truth, ids);
            std::vector<Image> got;
            for (std::size_t k = 0; k < gWays.size(); ++k) m.make(f, gWays[k].mode | (split ? 8 : 0)), got.push_back(m.read()), add(s[k + 2], got.back(), truth, ids);
            if (photo && n == last && image == 3) {
                const std::string name = "dificil-" + std::to_string(which);
                std::vector<const Image*> list{&x};
                for (const Image& g : got) list.push_back(&g);
                list.push_back(&truth);
                std::vector<Image> maps;  // error de cada una, tres veces más claro
                if (gMap) {
                    for (const Image* g : list) {
                        maps.push_back(*g);
                        for (std::size_t i = 0; i < truth.rgb.size(); ++i) maps.back().rgb[i] = std::abs(g->rgb[i] - truth.rgb[i]) * 3;
                    }
                    maps.back() = real;
                    for (std::size_t i = 0; i < maps.size(); ++i) list[i] = &maps[i];
                }
                saveBmp(name + "-todo.bmp", list, gCrop[0], gCrop[1], gCrop[2], gCrop[3]);
            }
        }
    }
    std::printf("-- %s%s\n%-22s %44s | cielo pared  piso colum rejas perso  arma orill  humo inter\n", kPaths[which], split ? ", con la imagen sin interfaz" : ui > 0 ? ", con interfaz" : "", "", "");
    show("repetir el real", s[0]);
    if (gStep <= 0) show("XeFG hoy", s[1]);
    for (std::size_t k = 0; k < gWays.size(); ++k) show(gWays[k].name.c_str(), s[k + 2]);
}
}  // namespace
int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);
    setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string what = argc > 1 ? argv[1] : "calidad", paths = argc > 2 ? argv[2] : "0123";
    gFlags = argc > 3 ? std::atoi(argv[3]) : 31;
    // Más argumentos: modos a comparar, como nombre=numero.
    for (int i = 4; i < argc; ++i) {
        const std::string a = argv[i];
        const auto eq = a.find('=');
        if (a == "mapa") { gMap = true; continue; }
        if (a.rfind("cuando=", 0) == 0) { sscanf_s(a.c_str() + 7, "%f,%f", &gFrom, &gStep); continue; }
        if (a.rfind("corte=", 0) == 0) { sscanf_s(a.c_str() + 6, "%d,%d,%d,%d", gCrop, gCrop + 1, gCrop + 2, gCrop + 3); continue; }
        gWays.push_back({a.substr(0, eq), static_cast<unsigned>(std::atoi(a.c_str() + eq + 1))});
    }
    if (gWays.empty()) gWays = {{"v2", 1 + 32 + 64 + 128}};
    try {
        Bench b(DXGI_FORMAT_R10G10B10A2_UNORM, 0x1002);
        b.warmUp(kIn);
        Mover3 m(b);
        if (what == "calidad" || what == "foto") {
            for (char c : paths) path(b, m, c - '0', 1, 0, what == "foto", false);
        } else if (what == "interfaz" || what == "fotointerfaz") {
            for (char c : paths) path(b, m, c - '0', 1, 1, what == "fotointerfaz", false);
            if (what == "fotointerfaz") return 0;
            hudlessOffered();
            Plugin::options.uiInterpolation = false;
            for (char c : paths) path(b, m, c - '0', 1, 1, false, true);
            for (Way& w : gWays) w.mode |= 16;
            std::puts("== solo como máscara");
            for (char c : paths) path(b, m, c - '0', 1, 1, what == "fotointerfaz", false);
        } else if (what == "camara") {
            for (char c : paths) {
                gPath = c - '0', m.forget();
                for (int n = 0; n <= 6; ++n) b.step(static_cast<float>(n), 1, kIn, n > 0, {1, true});
                m.jitter = [](float& x, float& y) { jitterOf(6, x, y); };
                m.newReal(1), m.make(0.5f, 1);
                float k[28];
                m.camera(k);
                std::printf("%s: coincide %.0f%%, giro %.5f %.5f %.5f, avance %.4f %.4f %.4f\n", kPaths[gPath], k[24] * 100, k[25], k[26], k[27], k[3], k[7], k[11]);
            }
        } else if (what == "graba") {  // la escena en el formato de las grabaciones, para probar repite.exe
            gPath = paths[0] - '0';
            const std::string dir = "graba-" + paths;
            CreateDirectoryA(dir.c_str(), nullptr);
            FILE* csv = nullptr;
            fopen_s(&csv, (dir + "/frames.csv").c_str(), "w");
            std::fputs("frame,ms,sigue,generadas,adelanta,conSinInterfaz,profAncho,profAlto,vecAncho,vecAlto,escalaX,escalaY,jitterX,jitterY,cerca,lejos,fov,invertida\n", csv);
            for (int n = 0; n < 24; ++n) {
                b.truth(static_cast<float>(n), 1, kIn, 1);
                const char* names[] = {"real", "profundidad", "vectores"};
                ID3D12Resource* from[] = {b.color_.Get(), b.depth_.Get(), b.motion_.Get()};
                for (int k = 0; k < 3; ++k) {
                    const Raw r = b.raw(from[k], kWrite);
                    FILE* f = nullptr;
                    fopen_s(&f, (dir + "/" + std::to_string(n) + "_" + names[k] + ".raw").c_str(), "wb");
                    fwrite(r.head, 4, 4, f), fwrite(r.bytes.data(), 1, r.bytes.size(), f), fclose(f);
                }
                float x, y;
                jitterOf(static_cast<float>(n), x, y);
                std::fprintf(csv, "%d,%d,1,1,0,0,%u,%u,%u,%u,%u,%u,%f,%f,0.1,0,1,1\n", n, n * 29, kIn.width, kIn.height, kIn.width, kIn.height, kIn.width, kIn.height, x, y);
            }
            fclose(csv);
        } else if (what == "tiempo") {
            gPath = 0;
            for (int n = 0; n < 5; ++n) b.step(static_cast<float>(n), 1, kIn, n > 0, {1, true});
            for (const Way& w : gWays) {
                std::vector<double> a, c;
                m.parts.clear();
                for (int i = 0; i < 150; ++i) a.push_back(m.newReal(w.mode)), c.push_back(m.make(0.5f, w.mode));
                std::sort(a.begin(), a.end()), std::sort(c.begin(), c.end());
                std::printf("%s: por frame real %.2f ms, por imagen %.2f ms\n", w.name.c_str(), a[75], c[75]);
                for (auto& [name, v] : m.parts) std::sort(v.begin(), v.end()), std::printf("   %s %.2f", name.c_str(), v[v.size() / 2]);
                std::printf("\n"), m.parts.clear();
            }
        }
    } catch (const std::exception& e) {
        std::printf("ERROR: %s\n", e.what());
        return 1;
    }
    return 0;
}
