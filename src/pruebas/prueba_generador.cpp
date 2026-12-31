// Genera con XeFG, FSR 3 o HelixSR por el mismo camino que el plugin y compara con el frame que de verdad toca a medio
// camino, en una escena de movimiento conocido. No abre ventana.
#include "adapters/d3d12/data_formats.h"
#include "adapters/d3d12/generation_stage.h"
#include "adapters/fsr3/fsr3_interpolator.h"
#include "adapters/ngx/helix_interpolator.h"
#include "adapters/xefg/hudless.h"
#include "adapters/xefg/xefg_interpolator.h"
#include "common/clock.h"

#include <DirectXPackedVector.h>
#include <d3dcompiler.h>
#include <dxgi1_6.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "Plugin.h"  // dlssg-to-xefg: su opción "UI interpolation"

namespace {

constexpr char kScene[] = R"(
cbuffer C : register(b0) { float2 outSize; float2 inSize; float t; float speed; float ui; };
RWTexture2D<float4> color : register(u0);
RWTexture2D<float> depth : register(u1);
RWTexture2D<float2> motion : register(u2);
static const float2 kPan = float2(6, 0), kMove = float2(40, 12);  // pixeles de pantalla por frame
static const float kRadius = 200;
float hash(float2 p) { return frac(sin(dot(p, float2(12.9898, 78.233))) * 43758.5453); }
float noise(float2 p) {
    float2 i = floor(p), f = frac(p);
    f = f * f * (3 - 2 * f);
    return lerp(lerp(hash(i), hash(i + float2(1, 0)), f.x), lerp(hash(i + float2(0, 1)), hash(i + 1), f.x), f.y);
}
float2 centre() { return float2(700, 500) + kMove * speed * t; }
[numthreads(8, 8, 1)] void paint(uint3 id : SV_DispatchThreadID) {
    float2 p = id.xy + 0.5;
    float2 b = p - kPan * speed * t;
    float3 c = lerp(float3(0.05, 0.20, 0.35), float3(0.35, 0.65, 0.75), noise(b / 90) * 0.6 + noise(b / 14) * 0.4);
    float2 o = p - centre(), s = o / 50;
    float check = smoothstep(-0.1, 0.1, sin(s.x * 3.1416) * sin(s.y * 3.1416));
    c = lerp(c, lerp(float3(0.75, 0.05, 0.05), float3(1.0, 0.12, 0.10), check), saturate(kRadius + 0.5 - length(o)));
    // Interfaz quieta: rayas finas, como letras, encima del fondo y del paso del objeto.
    if (ui > 0 && all(id.xy >= uint2(900, 560)) && all(id.xy < uint2(1300, 660)) && ((id.x / 6 + id.y / 12) % 2)) c = float3(0.95, 0.95, 0.9);
    color[id.xy] = float4(c, 1);
}
[numthreads(8, 8, 1)] void data(uint3 id : SV_DispatchThreadID) {
    // Fuera de la esquina útil hay basura, como en un juego con resolución dinámica.
    if (any(id.xy >= (uint2)inSize)) { depth[id.xy] = 1; motion[id.xy] = 0.3; return; }
    float2 p = (id.xy + 0.5) * outSize / inSize;
    bool object = length(p - centre()) < kRadius;
    depth[id.xy] = object ? 0.5 : 0.05;                          // invertida: más cerca, más alto
    motion[id.xy] = -(object ? kMove : kPan) * speed / outSize;  // de ahora hacia el frame anterior
}
)";

constexpr ImageSize kOut{3440, 1440};

constexpr int kXefg = 0, kFsr3 = 1, kHelix = 2;
std::atomic<int> chosen = kXefg;

struct Image {
    std::vector<float> rgb;
};

class Bench {
public:
    Bench(DXGI_FORMAT format, UINT vendor, DataFormat depth = DataFormat::R32Float) : format_(format), depthFormat_(depth) {
        ComPtr<IDXGIFactory4> factory;
        HR(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)));
        ComPtr<IDXGIAdapter1> adapter;
        for (UINT i = 0; !device_ && factory->EnumAdapters1(i, &adapter) == S_OK; ++i) {
            DXGI_ADAPTER_DESC1 d{};
            HR(adapter->GetDesc1(&d));
            if (d.VendorId == vendor) HR(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device_)));
        }
        if (!device_) throw std::runtime_error("no hay GPU de esa marca");
        const D3D12_COMMAND_QUEUE_DESC qd{};
        HR(device_->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue_)));
        list_.create(device_.Get(), D3D12_COMMAND_LIST_TYPE_DIRECT);
        constexpr auto kUav = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
        constexpr auto kFlag = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        color_ = createTexture(device_.Get(), format, kOut.width, kOut.height, kUav, kFlag);
        depth_ = createTexture(device_.Get(), dxgiOf(depth), kOut.width, kOut.height, kUav, kFlag);
        motion_ = createTexture(device_.Get(), DXGI_FORMAT_R16G16_FLOAT, kOut.width, kOut.height, kUav, kFlag);
        createScene();
        frames_ = std::make_shared<OutputFrames>(device_.Get(), format, kOut, 3);
        stage_ = std::make_unique<GenerationStage>(frames_, 3, InterpolatorChoice{[] { return chosen.load(); },
                                                                                  [](int which, ID3D12Device* d) { return which == kFsr3 ? createFsr3(d) : which == kHelix ? createHelix(d) : createXefg(d); },
                                                                                  [](int which, const std::string&) { if (which != kXefg) chosen = kXefg; return which != kXefg; }});
    }
    ~Bench() { stage_->drain(); }

    // El frame t, por el mismo camino que en el plugin. Devuelve si hay generado y cuánto tardó.
    bool step(float t, float speed, ImageSize in, bool follows, Generation wanted = {1}, double* ms = nullptr, float ui = 0) {
        const std::size_t f = ++value_ % 3;
        FrameInputs inputs;
        inputs.depth = inputs.motion = in;
        inputs.depthFormat = depthFormat_;
        if (!frames_->prepareGeneration(f, inputs)) throw std::runtime_error("sin imágenes para generar");
        const FrameImages& to = (*frames_)[f];
        const bool separateUi = ui > 0 && wantsHudless();
        if (separateUi) {
            if (!frames_->prepareHudless()) throw std::runtime_error("sin imagen para la que va sin interfaz");
            paint(t, speed, in);
            copyTo(to.hudless.Get(), color_.Get());
        }
        paint(t, speed, in, ui);
        copyTo(to.real.Get(), color_.Get());
        copyTo(to.depth.Get(), depth_.Get());
        copyTo(to.motion.Get(), motion_.Get());
        HR(queue_->Signal(frames_->received(), value_));
        drainQueue(device_.Get(), queue_.Get(), "escena");
        inputs.motionScaleX = static_cast<float>(in.width);
        inputs.motionScaleY = static_cast<float>(in.height);
        inputs.cameraNear = cameraNear;
        inputs.cameraFar = cameraFar;
        inputs.cameraFov = 1;
        inputs.depthInverted = true;
        inputs.motionJittered = jittered;
        inputs.color = color;
        if (motion.width) inputs.motion = motion;
        inputs.separateUi = inputs.hudless = separateUi;
        const double start = nowMs();
        const Generation made = stage_->prepare(f, &inputs, follows, wanted, value_);
        for (unsigned image = 1; image <= wanted.count; ++image) {
            stage_->notifyWhenReady(value_, image, nullptr);
            if (ms) ms[image - 1] = nowMs() - start;
        }
        return made == wanted;
    }
    bool jittered = false;  // la escena no tiene jitter: solo cambia con qué opciones se crea el generador
    ColorEncoding color = ColorEncoding::Srgb;
    ImageSize motion{};  // si no es el de los datos
    float cameraNear = 0.1f, cameraFar = 1000;
    // Espera a que el generador esté listo, con frames de verdad que mientras tanto pasan sin generar.
    void warmUp(ImageSize in) {
        const double limit = nowMs() + 20'000;
        double longest = 0, ms = 0;
        while (!step(0, 1, in, true, {1}, &ms)) {
            longest = std::max(longest, ms);
            if (nowMs() > limit) throw std::runtime_error("el generador no quedó listo: ver mgpu-xefg.log");
        }
        std::printf("mientras se preparaba, el frame más lento tardó %.1f ms\n", longest);
    }
    Image real() { return read((*frames_)[value_ % 3].real.Get(), D3D12_RESOURCE_STATE_COMMON); }
    Image generated(unsigned image = 1) { return read((*frames_)[value_ % 3].generated[image - 1].Get(), D3D12_RESOURCE_STATE_COMMON); }
    Image truth(float t, float speed, ImageSize in, float ui = 0) {
        paint(t, speed, in, ui);
        return read(color_.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    }

private:
    void createScene() {
        D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 3, 0, 0, 0};
        D3D12_ROOT_PARAMETER params[2]{};
        params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[0].Constants.Num32BitValues = 7;
        params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[1].DescriptorTable = {1, &range};
        const D3D12_ROOT_SIGNATURE_DESC rd{2, params, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE};
        ComPtr<ID3DBlob> blob, errors;
        HR(D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &errors));
        HR(device_->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root_)));
        const auto pipeline = [&](const char* entry, ComPtr<ID3D12PipelineState>& out) {
            ComPtr<ID3DBlob> code, why;
            if (FAILED(D3DCompile(kScene, sizeof(kScene) - 1, nullptr, nullptr, nullptr, entry, "cs_5_0", 0, 0, &code, &why)))
                throw std::runtime_error(static_cast<const char*>(why->GetBufferPointer()));
            D3D12_COMPUTE_PIPELINE_STATE_DESC pd{};
            pd.pRootSignature = root_.Get();
            pd.CS = {code->GetBufferPointer(), code->GetBufferSize()};
            HR(device_->CreateComputePipelineState(&pd, IID_PPV_ARGS(&out)));
        };
        pipeline("paint", paint_);
        pipeline("data", data_);
        const D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 3, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
        HR(device_->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heap_)));
        auto cpu = heap_->GetCPUDescriptorHandleForHeapStart();
        for (ID3D12Resource* r : {color_.Get(), depth_.Get(), motion_.Get()}) {
            device_->CreateUnorderedAccessView(r, nullptr, nullptr, cpu);
            cpu.ptr += device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        }
    }
    void run(const char* what) {
        list_.submit(queue_.Get());
        drainQueue(device_.Get(), queue_.Get(), what);
    }
    void paint(float t, float speed, ImageSize in, float ui = 0) {
        list_.begin();
        ID3D12DescriptorHeap* heaps[] = {heap_.Get()};
        list_.list->SetDescriptorHeaps(1, heaps);
        list_.list->SetComputeRootSignature(root_.Get());
        list_.list->SetComputeRootDescriptorTable(1, heap_->GetGPUDescriptorHandleForHeapStart());
        const float constants[] = {static_cast<float>(kOut.width), static_cast<float>(kOut.height), static_cast<float>(in.width),
                                   static_cast<float>(in.height), t, speed, ui};
        list_.list->SetComputeRoot32BitConstants(0, 7, constants, 0);
        for (ID3D12PipelineState* p : {paint_.Get(), data_.Get()}) {
            list_.list->SetPipelineState(p);
            list_.list->Dispatch((kOut.width + 7) / 8, (kOut.height + 7) / 8, 1);
        }
        run("escena");
    }
    void copyTo(ID3D12Resource* to, ID3D12Resource* from) {
        list_.begin();
        const D3D12_RESOURCE_BARRIER in[] = {transition(from, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE),
                                             transition(to, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_DEST)};
        list_.list->ResourceBarrier(2, in);
        const auto d = to->GetDesc();
        const D3D12_BOX box{0, 0, 0, static_cast<UINT>(d.Width), d.Height, 1};
        copyRegion(list_.list.Get(), to, from, &box);
        const D3D12_RESOURCE_BARRIER out[] = {transition(from, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS),
                                              transition(to, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_COMMON)};
        list_.list->ResourceBarrier(2, out);
        run("copia");
    }
    Image read(ID3D12Resource* r, D3D12_RESOURCE_STATES state) {
        const auto d = r->GetDesc();
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
        UINT64 size = 0;
        device_->GetCopyableFootprints(&d, 0, 1, 0, &fp, nullptr, nullptr, &size);
        D3D12_RESOURCE_DESC bd{};
        bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        bd.Width = size;
        bd.Height = bd.DepthOrArraySize = bd.MipLevels = 1;
        bd.SampleDesc.Count = 1;
        bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        D3D12_HEAP_PROPERTIES hp{};
        hp.Type = D3D12_HEAP_TYPE_READBACK;
        ComPtr<ID3D12Resource> buffer;
        HR(device_->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&buffer)));
        list_.begin();
        const auto in = transition(r, state, D3D12_RESOURCE_STATE_COPY_SOURCE), out = transition(r, D3D12_RESOURCE_STATE_COPY_SOURCE, state);
        list_.list->ResourceBarrier(1, &in);
        D3D12_TEXTURE_COPY_LOCATION to{buffer.Get(), D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, {}};
        to.PlacedFootprint = fp;
        const D3D12_TEXTURE_COPY_LOCATION from{r, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
        list_.list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
        list_.list->ResourceBarrier(1, &out);
        run("lectura");
        Image image;
        image.rgb.resize(std::size_t{3} * kOut.width * kOut.height);
        void* data = nullptr;
        HR(buffer->Map(0, nullptr, &data));
        const bool ten = format_ == DXGI_FORMAT_R10G10B10A2_UNORM;
        for (UINT y = 0; y < kOut.height; ++y) {
            const auto* row = reinterpret_cast<const UINT*>(static_cast<const BYTE*>(data) + std::size_t{y} * fp.Footprint.RowPitch);
            const auto* half = reinterpret_cast<const DirectX::PackedVector::HALF*>(row);
            for (UINT x = 0; x < kOut.width; ++x) {
                for (UINT c = 0; c < 3; ++c)
                    image.rgb[(std::size_t{y} * kOut.width + x) * 3 + c] =
                        format_ == DXGI_FORMAT_R16G16B16A16_FLOAT ? DirectX::PackedVector::XMConvertHalfToFloat(half[x * 4 + c])
                        : ten ? static_cast<float>(row[x] >> (10 * c) & 1023) / 1023.f : static_cast<float>(row[x] >> (8 * c) & 255) / 255.f;
            }
        }
        buffer->Unmap(0, nullptr);
        return image;
    }

    const DXGI_FORMAT format_;
    const DataFormat depthFormat_;
    ComPtr<ID3D12Device> device_;
    ComPtr<ID3D12CommandQueue> queue_;
    Commands list_;
    ComPtr<ID3D12Resource> color_, depth_, motion_;
    ComPtr<ID3D12RootSignature> root_;
    ComPtr<ID3D12PipelineState> paint_, data_;
    ComPtr<ID3D12DescriptorHeap> heap_;
    std::shared_ptr<OutputFrames> frames_;
    std::unique_ptr<GenerationStage> stage_;
    UINT64 value_ = 0;
};

// Más alto, más parecidas.
double psnr(const Image& a, const Image& b) {
    double sum = 0;
    for (std::size_t i = 0; i < a.rgb.size(); ++i) {
        const double d = static_cast<double>(a.rgb[i]) - b.rgb[i];
        sum += d * d;
    }
    return sum == 0 ? 99 : -10 * std::log10(sum / static_cast<double>(a.rgb.size()));
}

struct Point {
    double x = -1, y = -1;
};
// Centro del objeto: lo único rojo de la escena.
Point object(const Image& i) {
    double x0 = 0, y0 = 0, n = 0;
    for (UINT y = 0; y < kOut.height; ++y) {
        for (UINT x = 0; x < kOut.width; ++x) {
            const float* c = &i.rgb[(std::size_t{y} * kOut.width + x) * 3];
            if (c[0] < 0.6f || c[1] > 0.25f) continue;
            x0 += x + 0.5;
            y0 += y + 0.5;
            ++n;
        }
    }
    return n > 0 ? Point{x0 / n, y0 / n} : Point{};
}

// first: resolución del primer frame, si el juego la cambia sin cortar.
// blur: con la red reducida, lo que ya se le midió de pérdida: hasta esos px más de error, y esos dB menos de margen.
bool compare(Bench& b, const char* name, ImageSize in, float speed, ImageSize first = {}, unsigned wanted = 1, double blur = 0) {
    b.step(0, speed, first.width ? first : in, false, {wanted});
    Image before = b.real();
    double worstGood = 99, bestRepeat = 0, worstError = 0;
    bool all = true;
    for (int n = 1; n <= 5; ++n) {
        const float t = static_cast<float>(n);
        all = b.step(t, speed, in, true, {wanted}) && all;
        const Image now = b.real();
        for (unsigned image = 1; image <= wanted; ++image) {
            const float when = t - 1 + static_cast<float>(image) / static_cast<float>(wanted + 1);
            const Image generated = b.generated(image), truth = b.truth(when, speed, in);
            const Point g = object(generated), c = object(truth);
            worstGood = std::min(worstGood, psnr(generated, truth));
            bestRepeat = std::max(bestRepeat, psnr(before, truth));
            worstError = std::max(worstError, std::hypot(g.x - c.x, g.y - c.y));
        }
        before = now;
    }
    // XeFG acerca la primera y la última imagen al real vecino. De 4x en adelante se nota más: se admiten 3 px,
    // menos de medio paso del objeto en 6x (3.5): cada imagen sigue más cerca de su sitio que del de otra.
    const bool ok = all && worstGood > bestRepeat + 6 - blur && worstError < (wanted < 3 ? 2 : 3) * speed + blur;
    std::printf("%s  %s: generado %.1f dB, repetir el anterior %.1f dB, objeto a %.2f px de su sitio\n", ok ? "bien" : "MAL ", name, worstGood,
                bestRepeat, worstError);
    return ok;
}

// Adelantando: lo generado va después del real. Se compara con repetir ese real, que es lo que se vería sin generar.
// Se admiten los errores que ya se le conocen (docs/analisis/latencia.md); lo que se vigila es que vaya hacia adelante.
bool compareAhead(Bench& b, unsigned wanted) {
    b.step(0, 1, {1720, 720}, false, {wanted, true});
    double worst = 99, gain = 99, error = 0;
    bool all = true;
    for (int n = 1; n <= 3; ++n) {
        const float t = static_cast<float>(n);
        all = b.step(t, 1, {1720, 720}, true, {wanted, true}) && all;
        const Image now = b.real();
        for (unsigned image = 1; image <= wanted; ++image) {
            const Image generated = b.generated(image), truth = b.truth(t + static_cast<float>(image) / static_cast<float>(wanted + 1), 1, {1720, 720});
            const Point g = object(generated), c = object(truth);
            const double good = psnr(generated, truth);
            worst = std::min(worst, good);
            gain = std::min(gain, good - psnr(now, truth));
            error = std::max(error, std::hypot(g.x - c.x, g.y - c.y));
        }
    }
    const bool ok = all && worst > 32 && gain > -1 && error < 15;
    std::printf("%s  adelantando en %ux: generado %.1f dB, %.1f más que repetir el real, objeto a %.1f px de su sitio\n", ok ? "bien" : "MAL ", wanted + 1, worst,
                gain, error);
    return ok;
}

// La interfaz, quieta delante del objeto que pasa: solo se compara su rectángulo.
double interfaceQuality(Bench& b, unsigned wanted) {
    double worst = 99;
    for (int n = 0; n <= 6; ++n) {
        const float t = static_cast<float>(n);
        const bool made = b.step(t, 1, {1720, 720}, n > 0, {wanted}, nullptr, 1);
        if (n < 2) continue;  // al cambiar de modo, el primero no tiene par
        if (!made) return 0;
        for (unsigned image = 1; image <= wanted; ++image) {
            const Image got = b.generated(image), truth = b.truth(t - 1 + static_cast<float>(image) / static_cast<float>(wanted + 1), 1, {1720, 720}, 1);
            double sum = 0;
            for (UINT y = 560; y < 660; ++y)
                for (UINT i = (y * kOut.width + 900) * 3; i < (y * kOut.width + 1300) * 3; ++i) sum += (got.rgb[i] - truth.rgb[i]) * (got.rgb[i] - truth.rgb[i]);
            worst = std::min(worst, -10 * std::log10(std::max(sum / (400.0 * 100 * 3), 1e-9)));
        }
    }
    return worst;
}
bool compareInterface(Bench& b, std::initializer_list<unsigned> counts = {1, 3}) {
    hudlessOffered();
    bool ok = true;
    for (unsigned wanted : counts) {
        Plugin::options.uiInterpolation = true;
        const double moved = interfaceQuality(b, wanted);
        Plugin::options.uiInterpolation = false;
        const double still = interfaceQuality(b, wanted);
        const bool good = moved > 0 && still > moved + 3;
        std::printf("%s  la interfaz en %ux: movida con la escena %.1f dB, aparte %.1f dB\n", good ? "bien" : "MAL ", wanted + 1, moved, still);
        ok = ok && good;
    }
    Plugin::options.uiInterpolation = true;
    return ok;
}

// Qué imágenes van a la mitad: las lejanas al centro, y nunca en 2x.
bool checkReduction() {
    const auto row = [](unsigned count) {
        std::string s;
        for (unsigned i = 0; i < count; ++i) s += static_cast<char>('0' + reductionFor(NetworkDetail::Fast, i, count));
        return s;
    };
    const bool ok = row(1) == "1" && row(2) == "12" && row(3) == "212" && row(4) == "2112" && row(5) == "22122" &&
                    reductionFor(NetworkDetail::Full, 0, 5) == 0 && reductionFor(NetworkDetail::ThreeQuarters, 0, 5) == 1 &&
                    reductionFor(NetworkDetail::Half, 0, 1) == 2 && reductionFor(NetworkDetail::Half, 2, 5) == 2;
    std::printf("%s  qué imágenes se reducen: 3x %s, 4x %s, 5x %s, 6x %s\n", ok ? "bien" : "MAL ", row(2).c_str(), row(3).c_str(), row(4).c_str(), row(5).c_str());
    return ok;
}

// Con la red reducida: que genere, que tarde menos y que la imagen siga en su sitio.
bool compareReduced(Bench& b) {
    const auto lastReady = [&](unsigned wanted) {
        std::vector<double> times;
        for (int i = 0; i < 80; ++i) {
            double ms[kMaxGenerated]{};
            b.step(static_cast<float>(i) / 10, 1, {1720, 720}, i > 0, {wanted}, ms);
            if (i >= 30) times.push_back(ms[wanted - 1]);  // antes puede estar preparando
        }
        std::sort(times.begin(), times.end());
        return times[times.size() / 2];
    };
    static const char* const kNames[] = {"completa", "a 3/4", "rápida", "a 1/2"};
    static_assert(std::size(kNames) == kNetworkDetails);
    bool ok = true;
    for (unsigned wanted : {1u, 3u, 5u}) {
        double previous = 0;
        for (int d = 0; d < kNetworkDetails; ++d) {
            networkDetail() = static_cast<NetworkDetail>(d);
            const double ms = lastReady(wanted);
            const std::string name = std::to_string(wanted + 1) + "x, red " + kNames[d] + ", " + std::to_string(ms).substr(0, 5) + " ms";
            ok = compare(b, name.c_str(), {1720, 720}, 1, {}, wanted, std::min(d, 2) * 1.5) && ok;
            const bool same = wanted == 1 && d == 2;  // en 2x no hay imágenes lejanas al centro
            if (d && !(ms < previous - (same ? -0.2 : 0.2))) {
                std::printf("MAL   no tarda menos: %.2f contra %.2f ms\n", ms, previous);
                ok = false;
            }
            previous = ms;
        }
    }
    networkDetail() = NetworkDetail::Full;
    return ok;
}

void measure(Bench& b) {
    for (unsigned wanted = 1; wanted <= kMaxGenerated; ++wanted) {
        std::vector<double> times[kMaxGenerated];
        for (int i = 0; i < 100; ++i) {
            double ms[kMaxGenerated]{};
            b.step(static_cast<float>(i) / 10, 1, {1720, 720}, i > 0, {wanted}, ms);
            for (unsigned k = 0; k < wanted; ++k) times[k].push_back(ms[k]);
        }
        std::printf("      %ux:", wanted + 1);
        for (unsigned k = 0; k < wanted; ++k) {
            std::sort(times[k].begin(), times[k].end());
            std::printf(" imagen %u lista a los %.2f ms (la más lenta de cada diez %.2f)", k + 1, times[k][50], times[k][90]);
        }
        std::printf("\n");
    }
}

// Cuánto tarda según la calidad de DLSS, que decide el tamaño de los datos. Los tamaños se turnan para que ninguno salga ganando por ir después.
void measureDataSizes(Bench& b) {
    struct Size {
        const char* name;
        ImageSize data;
        std::vector<double> times[2];
    };
    Size sizes[] = {{"Performance", {1720, 720}, {}}, {"Quality", {2293, 960}, {}}, {"Ultra Quality", {2646, 1107}, {}}, {"DLAA", {3440, 1440}, {}}};
    b.warmUp({1720, 720});
    for (int round = 0; round < 3; ++round) {
        for (Size& s : sizes) {
            for (unsigned k = 0; k < 2; ++k) {
                const unsigned wanted = k ? 3 : 1;
                for (int i = 0; i < 70; ++i) {
                    double ms[kMaxGenerated]{};
                    b.step(static_cast<float>(i) / 10, 1, s.data, i > 0, {wanted}, ms);
                    if (i >= 30) s.times[k].push_back(ms[wanted - 1]);  // antes puede estar preparando
                }
            }
        }
    }
    for (Size& s : sizes) {
        for (auto& t : s.times) std::sort(t.begin(), t.end());
        std::printf("%-14s %ux%u: 2x %.2f ms, 4x %.2f ms\n", s.name, s.data.width, s.data.height, s.times[0][s.times[0].size() / 2], s.times[1][s.times[1].size() / 2]);
    }
}

// OptiScaler escribe cercano + 1 cuando la cámara no tiene plano lejano: debe dar lo mismo que uno lejanísimo.
bool compareInfinite(Bench& b) {
    Image made[4];
    const float fars[] = {b.cameraNear * 1e7f, b.cameraNear + 1.0f, INFINITY, b.cameraNear + 1.001f};  // el último sí es un plano a un metro
    for (int i = 0; i < 4; ++i) {
        b.cameraFar = fars[i];
        for (int n = 0; n < 4; ++n) b.step(static_cast<float>(n), 20, {1720, 720}, n > 0);
        made[i] = b.generated();
    }
    b.cameraFar = 1000;
    // FSR 3 no repite bit a bit: con la misma cámara salen de 82 dB para arriba.
    const double wrong = psnr(made[0], made[3]);
    const bool same = psnr(made[0], made[1]) > 80 && psnr(made[0], made[2]) > 80 && wrong < 70;
    std::printf("%s  cámara sin plano lejano (tomarlo como real daría otra imagen, a %.1f dB)\n", same ? "bien" : "MAL ", wrong);
    return same;
}

// Lo que FSR 3 hace distinto: solo 2x, y se cambia por XeFG y de vuelta sin cortar.
bool testFsr3(UINT vendor) {
    bool ok = true;
    for (const auto format : {DXGI_FORMAT_R10G10B10A2_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM}) {
        chosen = kFsr3;
        Bench b(format, vendor);
        std::printf("FSR 3, %s\n", format == DXGI_FORMAT_R8G8B8A8_UNORM ? "8 bits" : "10 bits");
        b.warmUp({1720, 720});
        ok = compare(b, "datos de 1720x720", {1720, 720}, 1) && ok;
        ok = compare(b, "de 1720x720 a 1146x480 sin cortar", {1146, 480}, 1, {1720, 720}) && ok;
        ok = compare(b, "datos de 3440x1440", {3440, 1440}, 1) && ok;
        ok = compare(b, "movimiento rápido", {1720, 720}, 2.5f) && ok;
        const bool more = b.step(6, 1, {1720, 720}, true, {3});
        std::printf("%s  pidiéndole 4x hace menos\n", more ? "MAL " : "bien");
        ok = !more && ok;
        ok = compareInterface(b, {1}) && ok;
        b.jittered = true;
        const bool kept = b.step(0, 1, {1720, 720}, false);
        std::printf("%s  si cambian sus opciones se crea otro\n", kept ? "MAL " : "bien");
        b.warmUp({1720, 720});
        ok = !kept && compare(b, "con las otras opciones", {1720, 720}, 1) && ok;
        b.jittered = false;
        for (const int next : {kXefg, kFsr3, kXefg}) {
            chosen = next;
            const bool old = b.step(0, 1, {1720, 720}, true);
            if (old) std::printf("MAL   sigue el generador de antes\n");
            b.warmUp({1720, 720});
            ok = !old && compare(b, next == kFsr3 ? "cambiado a FSR 3" : "cambiado a XeFG", {1720, 720}, 1) && ok;
        }
        ok = compare(b, "XeFG en 4x, después de los cambios", {1720, 720}, 1, {}, 3) && ok;
        chosen = kFsr3;
        b.warmUp({1720, 720});
        const auto unreadable = [&](int frames) {
            bool made = false;
            b.motion = {1000, 500};
            for (int i = 0; i < frames; ++i) made = b.step(1, 1, {1720, 720}, true) || made;
            b.motion = {};
            return !made;
        };
        ok = unreadable(3) && chosen == kFsr3 && b.step(0, 1, {1720, 720}, false) && compare(b, "tras tres frames que no puede leer, sigue FSR 3", {1720, 720}, 1) && ok;
        ok = unreadable(30) && chosen == kXefg && ok;
        b.warmUp({1720, 720});
        ok = compare(b, "tras treinta, sigue XeFG", {1720, 720}, 1) && ok;
        chosen = kFsr3;
        b.warmUp({1720, 720});
        const bool failed = unreadable(30) && chosen == kXefg;
        chosen = kFsr3;  // el usuario lo vuelve a elegir antes de que llegue otro frame
        b.warmUp({1720, 720});
        ok = failed && !b.step(6, 1, {1720, 720}, true, {3}) && compare(b, "elegido otra vez tras fallar, vuelve FSR 3", {1720, 720}, 1) && ok;
        ok = compareInfinite(b) && ok;
        std::vector<double> times;
        for (int i = 0; i < 100; ++i) {
            double ms = 0;
            b.step(static_cast<float>(i) / 10, 1, {1720, 720}, i > 0, {1}, &ms);
            times.push_back(ms);
        }
        std::sort(times.begin(), times.end());
        std::printf("      2x: lista a los %.2f ms (la más lenta de cada diez %.2f)\n", times[50], times[90]);
    }
    // Los mismos números leídos como HDR: lo que se mira es que genere y en su sitio.
    chosen = kFsr3;
    for (const bool wide : {false, true}) {
        Bench b(wide ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_R10G10B10A2_UNORM, vendor);
        b.color = wide ? ColorEncoding::ScRgb : ColorEncoding::Pq;
        b.warmUp({1720, 720});
        ok = compare(b, wide ? "FSR 3, HDR de 16 bits (scRGB)" : "FSR 3, HDR10", {1720, 720}, 1) && ok;
        ok = compare(b, "movimiento rápido", {1720, 720}, 2.5f) && ok;
    }
    chosen = kXefg;
    return ok;
}

// Genera a la mitad por lado: se le admite más desenfoque que a XeFG. Se cambia por los otros y de vuelta sin cortar.
bool testHelix(UINT vendor) {
    bool ok = true;
    for (const auto format : {DXGI_FORMAT_R10G10B10A2_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM}) {
        chosen = kHelix;
        Bench b(format, vendor);
        std::printf("HelixSR, %s\n", format == DXGI_FORMAT_R8G8B8A8_UNORM ? "8 bits" : "10 bits");
        b.warmUp({1720, 720});
        if (chosen != kHelix) return std::printf("MAL   HelixSR no arrancó: ver mgpu-xefg.log\n"), false;
        ok = compare(b, "datos de 1720x720", {1720, 720}, 1) && ok;
        // Con otro tamaño de datos se crea otro. Soltar el de antes detiene ~12 ms; rehacerse él solo, ~54.
        for (const ImageSize in : {ImageSize{1146, 480}, ImageSize{3440, 1440}, ImageSize{1720, 720}}) {
            double ms = 0;
            const bool kept = b.step(0, 1, in, true, {1}, &ms);
            if (kept || ms > 25) std::printf("MAL   al cambiar el tamaño de los datos: %s, %.1f ms\n", kept ? "sigue el de antes" : "se detuvo", ms);
            b.warmUp(in);
            ok = !kept && ms <= 25 && compare(b, ("cambia a datos de " + std::to_string(in.width) + "x" + std::to_string(in.height)).c_str(), in, 1) && ok;
        }
        ok = compare(b, "movimiento rápido", {1720, 720}, 2.5f) && ok;
        for (unsigned wanted = 2; wanted <= kMaxGenerated; ++wanted) ok = compare(b, (std::to_string(wanted + 1) + "x").c_str(), {1720, 720}, 1, {}, wanted) && ok;
        ok = compareInterface(b) && ok;
        for (const int next : {kXefg, kHelix, kFsr3, kHelix}) {
            chosen = next;
            const bool old = b.step(0, 1, {1720, 720}, true);
            if (old) std::printf("MAL   sigue el generador de antes\n");
            b.warmUp({1720, 720});
            static const char* const kNames[] = {"cambiado a XeFG", "cambiado a FSR 3", "cambiado a HelixSR"};
            ok = !old && chosen == next && compare(b, kNames[next], {1720, 720}, 1) && ok;
        }
        measure(b);
        // Resolución dinámica: no se queda rehaciéndose sin fin.
        for (int i = 0; i < 12 && chosen == kHelix; ++i) b.warmUp(i % 2 ? ImageSize{1720, 720} : ImageSize{1146, 480});
        std::printf("%s  con resolución dinámica vuelve a XeFG\n", chosen == kXefg ? "bien" : "MAL ");
        ok = chosen == kXefg && ok;
        chosen = kHelix;
    }
    for (const bool wide : {false, true}) {
        Bench b(wide ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_R10G10B10A2_UNORM, vendor);
        b.color = wide ? ColorEncoding::ScRgb : ColorEncoding::Pq;
        b.warmUp({1720, 720});
        ok = chosen == kHelix && compare(b, wide ? "HelixSR, HDR de 16 bits (scRGB)" : "HelixSR, HDR10", {1720, 720}, 1) && ok;
        ok = compare(b, "movimiento rápido", {1720, 720}, 2.5f) && ok;
    }
    chosen = kXefg;
    return ok;
}

}  // namespace

// Con --fsr3 o --helix prueba ese y los cambios entre ellos. HelixSR no viene aquí: hay que ponerlo donde diga el registro.
// Con --tamanos solo mide con los datos de cada calidad de DLSS.
// Con --nvidia genera en ella, como si fuera la segunda GPU.
int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);
    const UINT vendor = argc > 1 && !std::strcmp(argv[1], "--nvidia") ? 0x10DE : 0x1002;
    try {
        if (argc > 1 && !std::strcmp(argv[1], "--tamanos")) {
            Bench b(DXGI_FORMAT_R8G8B8A8_UNORM, vendor);
            measureDataSizes(b);
            return 0;
        }
        if (argc > 1 && (!std::strcmp(argv[1], "--fsr3") || !std::strcmp(argv[1], "--helix"))) {
            const bool ok = argv[1][2] == 'f' ? testFsr3(vendor) : testHelix(vendor);
            std::printf(ok ? "todo bien\n" : "FALLÓ\n");
            return ok ? 0 : 1;
        }
        bool ok = true;
        for (const auto format : {DXGI_FORMAT_R10G10B10A2_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM}) {
            Bench b(format, vendor);
            std::printf("%s\n", format == DXGI_FORMAT_R8G8B8A8_UNORM ? "8 bits" : "10 bits");
            b.warmUp({1720, 720});
            ok = compare(b, "datos de 1720x720", {1720, 720}, 1) && ok;
            ok = compare(b, "cambia a 1146x480", {1146, 480}, 1) && ok;
            ok = compare(b, "de 1720x720 a 1146x480 sin cortar", {1146, 480}, 1, {1720, 720}) && ok;
            ok = compare(b, "de 1146x480 a 1720x720 sin cortar", {1720, 720}, 1, {1146, 480}) && ok;
            ok = compare(b, "movimiento rápido", {1720, 720}, 2.5f) && ok;
            for (unsigned wanted = 2; wanted <= kMaxGenerated; ++wanted) {
                const std::string name = std::to_string(wanted + 1) + "x";
                ok = compare(b, name.c_str(), {1720, 720}, 1, {}, wanted) && ok;
                if (wanted == 2 || wanted == kMaxGenerated) ok = compare(b, (name + ", movimiento rápido").c_str(), {1720, 720}, 2.5f, {}, wanted) && ok;
            }
            for (unsigned wanted : {1u, 3u, 5u}) ok = compareAhead(b, wanted) && ok;
            ok = compare(b, "interpolando otra vez", {1720, 720}, 1) && ok;
            if (vendor == 0x1002) ok = checkReduction() && compareReduced(b) && ok;
            ok = compareInterface(b) && ok;
            ok = compare(b, "red completa otra vez", {1720, 720}, 1) && ok;
            measure(b);
        }
        for (const auto depth : {DataFormat::R16Float, DataFormat::R16Unorm}) {
            std::printf("profundidad de 16 bits, %s\n", depth == DataFormat::R16Float ? "float (FFXVI)" : "unorm");
            Bench b(DXGI_FORMAT_R8G8B8A8_UNORM, vendor, depth);
            b.warmUp({1720, 720});
            for (unsigned wanted : {1u, 3u}) ok = compare(b, (std::to_string(wanted + 1) + "x").c_str(), {1720, 720}, 1, {}, wanted) && ok;
            ok = compare(b, "movimiento rápido", {1720, 720}, 2.5f) && ok;
        }
        std::printf(ok ? "todo bien\n" : "FALLÓ\n");
        return ok ? 0 : 1;
    } catch (const std::exception& e) {
        std::printf("ERROR: %s\n", e.what());
        return 1;
    }
}
