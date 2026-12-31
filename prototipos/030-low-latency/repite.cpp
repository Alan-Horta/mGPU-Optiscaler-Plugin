// Repite una grabación del plugin (graba/): toma un frame sí y uno no, adivina el que falta y lo compara con el de verdad.
// repite.exe <carpeta> [nombre=modo ...]
#define CUALQUIER_TAMANO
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
#include <fstream>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <thread>
#include "Plugin.h"
#define main main_xefg
#define private public
#include "escena_dificil.cpp"
#undef private
#undef main
namespace {
ImageSize kIn{1720, 720};
constexpr auto kRead = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
constexpr auto kWrite = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
#include "mover3.h"

struct Frame {
    Raw real, bare;
    std::vector<float> depth, motion;  // depth: 0.1 / distancia; motion: hacia el anterior, en fracción de pantalla
    std::map<std::string, double> n;
};
bool load(const std::string& path, Raw& r) {
    std::ifstream f(path, std::ios::binary);
    if (!f.read(reinterpret_cast<char*>(r.head), 16)) return false;
    r.bytes.assign(std::istreambuf_iterator<char>(f), {});
    return true;
}
float half(unsigned short h) {
    const int e = h >> 10 & 31, m = h & 1023;
    const float v = e == 0 ? std::ldexp(static_cast<float>(m), -24) : e == 31 ? 0 : std::ldexp(static_cast<float>(m + 1024), e - 25);
    return h & 0x8000 ? -v : v;
}
unsigned short toHalf(float v) {
    const unsigned short s = v < 0 ? 0x8000 : 0;
    int e;
    const float m = std::frexp(std::abs(v), &e);
    if (v == 0 || e < -13) return s;
    return static_cast<unsigned short>(s | std::min((e + 14) << 10 | (static_cast<int>(m * 2048 + 0.5f) - 1024), 0x7BFF));
}
float at(const Raw& r, UINT x, UINT y, int c) {
    const BYTE* p = r.bytes.data() + std::size_t{y} * r.head[2];
    const auto h = [&](int channels) { return half(reinterpret_cast<const unsigned short*>(p)[x * channels + c]); };
    switch (r.head[3]) {
        case DXGI_FORMAT_R32_TYPELESS: case DXGI_FORMAT_D32_FLOAT: case DXGI_FORMAT_R32_FLOAT: return reinterpret_cast<const float*>(p)[x];
        case DXGI_FORMAT_R16_FLOAT: return h(1);
        case DXGI_FORMAT_R16_UNORM: case DXGI_FORMAT_R16_TYPELESS: return reinterpret_cast<const unsigned short*>(p)[x] / 65535.f;
        case DXGI_FORMAT_R16G16_FLOAT: case DXGI_FORMAT_R16G16_TYPELESS: return h(2);
        case DXGI_FORMAT_R32G32_FLOAT: return reinterpret_cast<const float*>(p)[x * 2 + c];
        case DXGI_FORMAT_R16G16B16A16_FLOAT: return h(4);
    }
    throw std::runtime_error("formato que no se conoce: " + std::to_string(r.head[3]));
}
std::vector<Frame> loadAll(const std::string& dir) {
    std::ifstream csv(dir + "/frames.csv");
    std::string line, cell;
    std::vector<std::string> names;
    std::getline(csv, line);
    for (std::stringstream s(line); std::getline(s, cell, ',');) names.push_back(cell);
    std::vector<Frame> all;
    while (std::getline(csv, line)) {
        Frame f;
        std::size_t k = 0;
        for (std::stringstream s(line); std::getline(s, cell, ',') && k < names.size();) f.n[names[k++]] = std::atof(cell.c_str());
        const std::string base = dir + "/" + std::to_string(all.size()) + "_";
        Raw depth, motion;
        if (!load(base + "real.raw", f.real) || !load(base + "profundidad.raw", depth) || !load(base + "vectores.raw", motion)) break;
        load(base + "sin_interfaz.raw", f.bare);
        const UINT w = static_cast<UINT>(f.n["profAncho"]), h = static_cast<UINT>(f.n["profAlto"]), mw = static_cast<UINT>(f.n["vecAncho"]), mh = static_cast<UINT>(f.n["vecAlto"]);
        if (all.empty()) kIn = {w, h}, kOut = {f.real.head[0], f.real.head[1]};
        if (w != kIn.width || h != kIn.height) break;  // cambió la resolución: hasta aquí
        // 1/distancia es una recta de la profundidad: de cerca y lejos sale cuál. La escala da igual.
        double z0 = std::min(f.n["cerca"], f.n["lejos"]), z1 = std::max(f.n["cerca"], f.n["lejos"]);
        if (z0 <= 0) z0 = z1 > 0 ? z1 : 0.1, z1 = 0;
        const double lift = z1 > z0 ? z0 / z1 : 0;  // con el fondo en el infinito es cero
        f.depth.resize(std::size_t{w} * h), f.motion.resize(std::size_t{w} * h * 2);
        for (UINT y = 0; y < h; ++y)
            for (UINT x = 0; x < w; ++x) {
                double d = at(depth, x, y, 0);
                if (f.n["invertida"] == 0) d = 1 - d;
                f.depth[std::size_t{y} * w + x] = static_cast<float>((d * (1 - lift) + lift) * 0.1 / z0);
                const UINT u = x * mw / w, v = y * mh / h;  // hay juegos con los vectores a otro tamaño
                f.motion[(std::size_t{y} * w + x) * 2] = static_cast<float>(at(motion, u, v, 0) * f.n["escalaX"] / mw);
                f.motion[(std::size_t{y} * w + x) * 2 + 1] = static_cast<float>(at(motion, u, v, 1) * f.n["escalaY"] / mh);
            }
        all.push_back(std::move(f));
    }
    return all;
}
Raw depthRaw(const Frame& f) {
    Raw r{{kIn.width, kIn.height, (kIn.width * 4 + 255) / 256 * 256, DXGI_FORMAT_R32_FLOAT}, {}};
    r.bytes.resize(std::size_t{r.head[2]} * kIn.height);
    for (UINT y = 0; y < kIn.height; ++y) std::memcpy(&r.bytes[std::size_t{y} * r.head[2]], &f.depth[std::size_t{y} * kIn.width], kIn.width * 4);
    return r;
}
// Los vectores de este al de dos antes: los suyos más los del anterior en el lugar de donde vino.
Raw motionRaw(const Frame& f, const Frame* before) {
    Raw r{{kIn.width, kIn.height, (kIn.width * 4 + 255) / 256 * 256, DXGI_FORMAT_R16G16_FLOAT}, {}};
    r.bytes.resize(std::size_t{r.head[2]} * kIn.height);
    for (UINT y = 0; y < kIn.height; ++y)
        for (UINT x = 0; x < kIn.width; ++x) {
            float u = f.motion[(std::size_t{y} * kIn.width + x) * 2], v = f.motion[(std::size_t{y} * kIn.width + x) * 2 + 1];
            if (before) {
                const int a = std::clamp(static_cast<int>(x + u * kIn.width + 0.5f), 0, static_cast<int>(kIn.width) - 1), b = std::clamp(static_cast<int>(y + v * kIn.height + 0.5f), 0, static_cast<int>(kIn.height) - 1);
                const float* m = &before->motion[(std::size_t(b) * kIn.width + a) * 2];
                u += m[0], v += m[1];
            }
            auto* p = reinterpret_cast<unsigned short*>(&r.bytes[std::size_t{y} * r.head[2]]) + x * 2;
            p[0] = toHalf(u), p[1] = toHalf(v);
        }
    return r;
}
struct Result { double db = 0, bad = 0; };
Result compare(const Image& a, const Image& b) {
    double sum = 0;
    const UINT bw = kOut.width / 16, bh = kOut.height / 16;
    std::vector<float> block(std::size_t{bw} * bh);
    for (UINT y = 0; y < bh * 16; ++y)
        for (UINT x = 0; x < bw * 16; ++x) {
            const std::size_t i = (std::size_t{y} * kOut.width + x) * 3;
            float e = 0;
            for (int c = 0; c < 3; ++c) e += (a.rgb[i + c] - b.rgb[i + c]) * (a.rgb[i + c] - b.rgb[i + c]);
            sum += e, block[y / 16 * bw + x / 16] += e;
        }
    Result r;
    r.db = -10 * std::log10(std::max(sum / (std::size_t{bw} * bh * 768.0), 1e-9));
    for (float e : block) r.bad += std::sqrt(e / 768) > 0.06;
    r.bad *= 100.0 / block.size();
    return r;
}
void saveBmp(const std::string& path, const std::vector<const Image*>& images) {
    const int w = kOut.width, h = kOut.height, W = w, H = (h + 8) * static_cast<int>(images.size()) - 8, row = (W * 3 + 3) & ~3;
    std::vector<unsigned char> px(static_cast<std::size_t>(row) * H, 0);
    for (std::size_t k = 0; k < images.size(); ++k)
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                for (int c = 0; c < 3; ++c) px[static_cast<std::size_t>(row) * (H - 1 - (static_cast<int>(k) * (h + 8) + y)) + x * 3 + 2 - c] = static_cast<unsigned char>(std::clamp(images[k]->rgb[(std::size_t(y) * w + x) * 3 + c], 0.f, 1.f) * 255 + 0.5f);
    BITMAPFILEHEADER fh{0x4D42, static_cast<DWORD>(54 + px.size()), 0, 0, 54};
    BITMAPINFOHEADER ih{40, W, H, 1, 24};
    FILE* f = nullptr;
    fopen_s(&f, path.c_str(), "wb");
    fwrite(&fh, 1, 14, f), fwrite(&ih, 1, 40, f), fwrite(px.data(), 1, px.size(), f), fclose(f);
}
}  // namespace
int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) return std::puts("repite.exe <carpeta> [nombre=modo ...]"), 1;
    const std::string dir = argv[1];
    std::vector<std::pair<std::string, unsigned>> ways;
    for (int i = 2; i < argc; ++i) if (const std::string a = argv[i]; a.find('=') != a.npos) ways.push_back({a.substr(0, a.find('=')), static_cast<unsigned>(std::atoi(a.c_str() + a.find('=') + 1))});
    if (ways.empty()) ways = {{"pasada nueva", 737}, {"y adivina interfaz", 741}};
    try {
        const std::vector<Frame> all = loadAll(dir);
        if (all.size() < 7) throw std::runtime_error("hacen falta al menos 7 frames");
        const auto format = static_cast<DXGI_FORMAT>(all[0].real.head[3]);
        if (format != DXGI_FORMAT_R10G10B10A2_UNORM && format != DXGI_FORMAT_R8G8B8A8_UNORM && format != DXGI_FORMAT_B8G8R8A8_UNORM) throw std::runtime_error("color en un formato que falta leer");
        const bool bare = !all[0].bare.bytes.empty();
        std::printf("%zu frames de %ux%u, datos de %ux%u, imagen sin interfaz: %s\n", all.size(), kOut.width, kOut.height, kIn.width, kIn.height, bare ? "sí" : "no");
        Bench b(format, 0x1002);
        FrameInputs in;
        in.depth = in.motion = kIn;
        in.motionScaleX = static_cast<float>(kIn.width), in.motionScaleY = static_cast<float>(kIn.height);
        in.cameraNear = 0.1f, in.cameraFar = 1000, in.depthInverted = true;
        in.cameraFov = static_cast<float>(all[0].n.count("fov") && all[0].n.at("fov") > 0.1 ? all[0].n.at("fov") : 1);
        const double limit = nowMs() + 20'000;
        while (!b.feed(all[0].real, depthRaw(all[0]), motionRaw(all[0], nullptr), bare ? &all[0].bare : nullptr, in, true, {1, true}))
            if (nowMs() > limit) throw std::runtime_error("el generador no quedó listo: ver mgpu-xefg.log");
        std::vector<std::unique_ptr<Mover3>> movers;
        for (std::size_t k = 0; k < ways.size(); ++k) movers.push_back(std::make_unique<Mover3>(b)), movers.back()->fov = in.cameraFov;
        std::vector<Result> sum(ways.size() + 2);
        std::vector<int> wins(ways.size());
        int count = 0;
        double worst = 1e9;
        std::printf("frame | repetir: dB, manchas | XeFG hoy |");
        for (const auto& w : ways) std::printf(" %s |", w.first.c_str());
        std::puts("");
        for (int start : {0, 1}) {
            for (auto& m : movers) m->forget();
            for (std::size_t n = start; n + 1 < all.size(); n += 2) {
                const Frame& f = all[n];
                const bool follows = n >= 2;
                in.jitterX = static_cast<float>(f.n.at("jitterX")), in.jitterY = static_cast<float>(f.n.at("jitterY"));
                b.feed(f.real, depthRaw(f), motionRaw(f, n >= 1 ? &all[n - 1] : nullptr), bare ? &f.bare : nullptr, in, follows, {1, true});
                for (std::size_t k = 0; k < ways.size(); ++k) {
                    movers[k]->jitter = [&](float& x, float& y) { x = in.jitterX, y = in.jitterY; };
                    movers[k]->newReal(ways[k].second | (bare ? 8 : 0));
                }
                if (n < 4) continue;  // que las dos junten pasado
                const Image real = b.real(), xefg = b.generated(1);
                b.put(b.scratch(), all[n + 1].real);
                const Image truth = b.read(b.scratch(), D3D12_RESOURCE_STATE_COMMON);
                std::vector<Image> got;
                for (std::size_t k = 0; k < ways.size(); ++k) movers[k]->make(0.5f, ways[k].second | (bare ? 8 : 0)), got.push_back(movers[k]->read());
                std::vector<Result> r{compare(real, truth), compare(xefg, truth)};
                for (const Image& g : got) r.push_back(compare(g, truth));
                std::printf("%5zu |", n + 1);
                for (std::size_t k = 0; k < r.size(); ++k) std::printf(" %5.1f %5.1f%% |", r[k].db, r[k].bad), sum[k].db += r[k].db, sum[k].bad += r[k].bad;
                std::puts("");
                for (std::size_t k = 0; k < ways.size(); ++k) wins[k] += r[k + 2].bad < r[1].bad;
                ++count;
                if (const double edge = r[1].bad - r[2].bad; edge < worst) worst = edge, saveBmp(dir + "/peor.bmp", {&xefg, &got[0], &truth});
            }
        }
        std::printf("media |");
        for (const Result& r : sum) std::printf(" %5.1f %5.1f%% |", r.db / count, r.bad / count);
        std::puts("");
        for (std::size_t k = 0; k < ways.size(); ++k) std::printf("%s: menos manchas que XeFG en %d de %d\n", ways[k].first.c_str(), wins[k], count);
        std::printf("el caso menos favorable está en %s/peor.bmp: XeFG, la pasada, lo correcto\n", dir.c_str());
    } catch (const std::exception& e) {
        std::printf("ERROR: %s\n", e.what());
        return 1;
    }
    return 0;
}
