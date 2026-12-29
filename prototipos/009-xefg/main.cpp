// Prototipo 009: genera frames con el XeFG de dlssg-to-xefg en una GPU, sin swapchain ni juego.
// La escena tiene un movimiento conocido, así que se puede dibujar también el frame que de verdad
// toca a medio camino y compararlo con el generado.
#include "../005-optiscaler-dos-gpus/comun.h"

#include "FrameGenerator.h"
#include "Util.h"

#include <d3dcompiler.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <variant>
#include <vector>

namespace {

constexpr char kScene[] = R"(
cbuffer C : register(b0) { float2 outSize; float2 inSize; float t; float speed; };
RWTexture2D<float4> color : register(u0);
RWTexture2D<float> depth : register(u1);
RWTexture2D<float2> motion : register(u2);

static const float2 kPan = float2(6, 0), kMove = float2(40, 12);  // pixeles de salida por frame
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
    float n = noise(b / 90) * 0.6 + noise(b / 14) * 0.4;
    float3 c = lerp(float3(0.05, 0.20, 0.35), float3(0.35, 0.65, 0.75), n);
    float2 o = p - centre();
    float2 s = o / 50;
    float check = smoothstep(-0.1, 0.1, sin(s.x * 3.1416) * sin(s.y * 3.1416));
    c = lerp(c, lerp(float3(0.75, 0.05, 0.05), float3(1.0, 0.12, 0.10), check), saturate(kRadius + 0.5 - length(o)));
    color[id.xy] = float4(c, 1);
}
[numthreads(8, 8, 1)] void data(uint3 id : SV_DispatchThreadID) {
    float2 p = (id.xy + 0.5) * outSize / inSize;
    bool object = length(p - centre()) < kRadius;
    depth[id.xy] = object ? 0.5 : 0.05;                               // invertida: más cerca, más alto
    motion[id.xy] = -(object ? kMove : kPan) * speed / outSize;       // de ahora hacia el frame anterior, como Requiem
}
)";

struct Options {
    UINT vendor = 0x1002;
    UINT width = 3440, height = 1440, inWidth = 1720, inHeight = 720;
    DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM;
    double fps = 60, seconds = 10;
    float speed = 1;
    bool debug = false, dump = false;
};

// Los parámetros que daría NGX. Las claves se fijan al inicio: por frame solo cambian valores.
class Parameters final : public NGXParameter {
public:
    void Set(const char* n, unsigned long long v) override { values_[n] = static_cast<double>(v); }
    void Set(const char* n, float v) override { values_[n] = static_cast<double>(v); }
    void Set(const char* n, double v) override { values_[n] = v; }
    void Set(const char* n, unsigned int v) override { values_[n] = static_cast<double>(v); }
    void Set(const char* n, int v) override { values_[n] = static_cast<double>(v); }
    void Set(const char*, ID3D11Resource*) override {}
    void Set(const char* n, ID3D12Resource* v) override { values_[n] = v; }
    void Set(const char*, void*) override {}

    NGXResult Get(const char* n, unsigned long long* v) const override { return number(n, v); }
    NGXResult Get(const char* n, float* v) const override { return number(n, v); }
    NGXResult Get(const char* n, double* v) const override { return number(n, v); }
    NGXResult Get(const char* n, unsigned int* v) const override { return number(n, v); }
    NGXResult Get(const char* n, int* v) const override { return number(n, v); }
    NGXResult Get(const char*, ID3D11Resource**) const override { return NGX_FAIL_INVALID_PARAMETER; }
    NGXResult Get(const char* n, ID3D12Resource** v) const override {
        const auto it = values_.find(n);
        if (it == values_.end() || !std::holds_alternative<ID3D12Resource*>(it->second)) return NGX_FAIL_INVALID_PARAMETER;
        *v = std::get<ID3D12Resource*>(it->second);
        return NGX_SUCCESS;
    }
    NGXResult Get(const char*, void**) const override { return NGX_FAIL_INVALID_PARAMETER; }
    void Reset() override { values_.clear(); }

private:
    template <class T>
    NGXResult number(const char* n, T* v) const {
        const auto it = values_.find(n);
        if (it == values_.end() || !std::holds_alternative<double>(it->second)) return NGX_FAIL_INVALID_PARAMETER;
        *v = static_cast<T>(std::get<double>(it->second));
        return NGX_SUCCESS;
    }
    std::map<std::string, std::variant<double, ID3D12Resource*>, std::less<>> values_;
};

// Espera precisa, para imitar el ritmo de un juego.
class Timer {
public:
    Timer() : timer_(CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS)) {}
    ~Timer() { CloseHandle(timer_); }
    Timer(const Timer&) = delete;
    Timer& operator=(const Timer&) = delete;
    void wait(double seconds) const {
        if (seconds <= 0) return;
        LARGE_INTEGER due;
        due.QuadPart = -static_cast<LONGLONG>(seconds * 1e7);
        if (SetWaitableTimer(timer_, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(timer_, INFINITE);
    }

private:
    const HANDLE timer_;
};

struct Image {
    UINT width = 0, height = 0;
    std::vector<float> rgb;
};

class Bench {
public:
    explicit Bench(const Options& o) : o_(o) {
        ComPtr<IDXGIFactory6> factory;
        if (o.debug) {
            ComPtr<ID3D12Debug> debug;
            HR(D3D12GetDebugInterface(IID_PPV_ARGS(&debug)));
            debug->EnableDebugLayer();
        }
        HR(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)));
        ComPtr<IDXGIAdapter1> adapter;
        for (UINT i = 0; SUCCEEDED(factory->EnumAdapters1(i, &adapter)); ++i) {
            DXGI_ADAPTER_DESC1 d{};
            HR(adapter->GetDesc1(&d));
            if (d.VendorId != o.vendor) continue;
            std::printf("GPU: %ls\n", d.Description);
            HR(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device_)));
            break;
        }
        if (!device_) throw std::runtime_error("no está esa GPU");
        const D3D12_COMMAND_QUEUE_DESC qd{D3D12_COMMAND_LIST_TYPE_DIRECT};
        HR(device_->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue_)));
        HR(device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator_)));
        HR(device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator_.Get(), nullptr, IID_PPV_ARGS(&list_)));
        HR(list_->Close());
        HR(device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_)));

        real_ = texture(o.width, o.height, o.format);
        truth_ = texture(o.width, o.height, o.format);
        generated_ = texture(o.width, o.height, o.format);
        depth_ = texture(o.inWidth, o.inHeight, DXGI_FORMAT_R32_FLOAT);
        motion_ = texture(o.inWidth, o.inHeight, DXGI_FORMAT_R16G16_FLOAT);
        createScene();
        createQueries();

        generator_ = std::make_shared<FrameGenerator>(device_.Get());
        p_.Set("DLSSG.Backbuffer", real_.Get());
        p_.Set("DLSSG.Depth", depth_.Get());
        p_.Set("DLSSG.MVecs", motion_.Get());
        p_.Set("DLSSG.OutputInterpolated", generated_.Get());
        p_.Set("DLSSG.DepthInverted", 1u);
        p_.Set("DLSSG.MvecScaleX", static_cast<float>(o.inWidth));
        p_.Set("DLSSG.MvecScaleY", static_cast<float>(o.inHeight));
        p_.Set("DLSSG.CameraNear", 0.1f);
        p_.Set("DLSSG.CameraFar", 1000.f);
        p_.Set("DLSSG.CameraFOV", 1.0f);
        p_.Set("DLSSG.MultiFrameCount", 1u);
        p_.Set("DLSSG.MultiFrameIndex", 1u);
    }
    ~Bench() {
        // Igual que el cierre de dlssg-to-xefg (Exports.cpp, Shutdown).
        generator_.reset();
        SpeedTest::Shutdown();
        NetworkPort::Shutdown();
        DeferredDestroy::Collect(true);
        NetworkPort::DropReleased();
        WaveMatrix::DropReleased();
        reportErrors(device_.Get(), "GPU");
    }

    // Un frame del juego y el generado entre él y el anterior. Devuelve los ms de GPU de XeFG.
    double step(float t, bool withTruth) {
        HR(allocator_->Reset());
        HR(list_->Reset(allocator_.Get(), nullptr));
        if (withTruth) paint(truth_.Get(), t - 0.5f, false);
        paint(real_.Get(), t, true);
        // Los estados en que dlssg-to-xefg espera cada textura.
        move(real_.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        move(depth_.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_DEST);
        move(motion_.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_DEST);
        list_->EndQuery(queries_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0);
        {
            const std::shared_lock evaluating(DeferredDestroy::destroying);
            DeferredDestroy::Collect();
            if (generator_->Evaluate(list_.Get(), p_) != NGX_SUCCESS) throw std::runtime_error("Evaluate falló: ver prueba.log");
        }
        list_->EndQuery(queries_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 1);
        list_->ResolveQueryData(queries_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0, 2, times_.Get(), 0);
        move(real_.Get(), D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        move(depth_.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        move(motion_.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        run();
        UINT64* ticks = nullptr;
        HR(times_->Map(0, nullptr, reinterpret_cast<void**>(&ticks)));
        const double ms = static_cast<double>(ticks[1] - ticks[0]) * 1000.0 / static_cast<double>(frequency_);
        times_->Unmap(0, nullptr);
        return ms;
    }
    Image real() { return read(real_.Get()); }
    Image truth() { return read(truth_.Get()); }
    Image generated() { return read(generated_.Get()); }

private:
    ComPtr<ID3D12Resource> texture(UINT w, UINT h, DXGI_FORMAT f) {
        D3D12_RESOURCE_DESC d{};
        d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        d.Width = w;
        d.Height = h;
        d.DepthOrArraySize = d.MipLevels = 1;
        d.Format = f;
        d.SampleDesc.Count = 1;
        d.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        const D3D12_HEAP_PROPERTIES hp{D3D12_HEAP_TYPE_DEFAULT};
        ComPtr<ID3D12Resource> r;
        HR(device_->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, nullptr, IID_PPV_ARGS(&r)));
        return r;
    }
    ComPtr<ID3D12Resource> readback(UINT64 size) {
        D3D12_RESOURCE_DESC d{};
        d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        d.Width = size;
        d.Height = d.DepthOrArraySize = d.MipLevels = 1;
        d.SampleDesc.Count = 1;
        d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        const D3D12_HEAP_PROPERTIES hp{D3D12_HEAP_TYPE_READBACK};
        ComPtr<ID3D12Resource> r;
        HR(device_->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&r)));
        return r;
    }
    void createScene() {
        D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 3, 0, 0, 0};
        D3D12_ROOT_PARAMETER params[2]{};
        params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[0].Constants.Num32BitValues = 6;
        params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[1].DescriptorTable = {1, &range};
        const D3D12_ROOT_SIGNATURE_DESC rd{2, params};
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
        const D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 6, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE};
        HR(device_->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heap_)));
        ID3D12Resource* const views[] = {real_.Get(), depth_.Get(), motion_.Get(), truth_.Get(), depth_.Get(), motion_.Get()};
        auto cpu = heap_->GetCPUDescriptorHandleForHeapStart();
        for (ID3D12Resource* r : views) {
            device_->CreateUnorderedAccessView(r, nullptr, nullptr, cpu);
            cpu.ptr += device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        }
    }
    void createQueries() {
        const D3D12_QUERY_HEAP_DESC qd{D3D12_QUERY_HEAP_TYPE_TIMESTAMP, 2};
        HR(device_->CreateQueryHeap(&qd, IID_PPV_ARGS(&queries_)));
        HR(queue_->GetTimestampFrequency(&frequency_));
        times_ = readback(16);
    }
    void move(ID3D12Resource* r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
        const auto b = transition(r, from, to);
        list_->ResourceBarrier(1, &b);
    }
    void paint(ID3D12Resource* target, float t, bool withData) {
        ID3D12DescriptorHeap* heaps[] = {heap_.Get()};
        list_->SetDescriptorHeaps(1, heaps);
        list_->SetComputeRootSignature(root_.Get());
        auto gpu = heap_->GetGPUDescriptorHandleForHeapStart();
        if (target == truth_.Get()) gpu.ptr += 3ull * device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        list_->SetComputeRootDescriptorTable(1, gpu);
        const float constants[] = {static_cast<float>(o_.width), static_cast<float>(o_.height), static_cast<float>(o_.inWidth),
                                   static_cast<float>(o_.inHeight), t, o_.speed};
        list_->SetComputeRoot32BitConstants(0, 6, constants, 0);
        list_->SetPipelineState(paint_.Get());
        list_->Dispatch((o_.width + 7) / 8, (o_.height + 7) / 8, 1);
        if (!withData) return;
        list_->SetPipelineState(data_.Get());
        list_->Dispatch((o_.inWidth + 7) / 8, (o_.inHeight + 7) / 8, 1);
    }
    void run() {
        HR(list_->Close());
        ID3D12CommandList* lists[] = {list_.Get()};
        queue_->ExecuteCommandLists(1, lists);
        HR(queue_->Signal(fence_.Get(), ++value_));
        HR(fence_->SetEventOnCompletion(value_, nullptr));
        HR(device_->GetDeviceRemovedReason());
    }
    Image read(ID3D12Resource* r) {
        const auto d = r->GetDesc();
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
        UINT64 size = 0;
        device_->GetCopyableFootprints(&d, 0, 1, 0, &fp, nullptr, nullptr, &size);
        const auto buffer = readback(size);
        HR(allocator_->Reset());
        HR(list_->Reset(allocator_.Get(), nullptr));
        move(r, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
        D3D12_TEXTURE_COPY_LOCATION to{buffer.Get(), D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};
        to.PlacedFootprint = fp;
        const D3D12_TEXTURE_COPY_LOCATION from{r, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
        list_->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
        move(r, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        run();
        Image image{static_cast<UINT>(d.Width), d.Height, {}};
        image.rgb.resize(size_t(3) * image.width * image.height);
        const BYTE* data = nullptr;
        HR(buffer->Map(0, nullptr, reinterpret_cast<void**>(const_cast<BYTE**>(&data))));
        const bool ten = d.Format == DXGI_FORMAT_R10G10B10A2_UNORM;
        for (UINT y = 0; y < image.height; ++y) {
            const auto* row = reinterpret_cast<const UINT*>(data + size_t(y) * fp.Footprint.RowPitch);
            for (UINT x = 0; x < image.width; ++x)
                for (UINT c = 0; c < 3; ++c)
                    image.rgb[(size_t(y) * image.width + x) * 3 + c] =
                        ten ? static_cast<float>(row[x] >> (10 * c) & 1023) / 1023.f : static_cast<float>(row[x] >> (8 * c) & 255) / 255.f;
        }
        buffer->Unmap(0, nullptr);
        return image;
    }

    const Options o_;
    ComPtr<ID3D12Device> device_;
    ComPtr<ID3D12CommandQueue> queue_;
    ComPtr<ID3D12CommandAllocator> allocator_;
    ComPtr<ID3D12GraphicsCommandList> list_;
    ComPtr<ID3D12Fence> fence_;
    UINT64 value_ = 0, frequency_ = 0;
    ComPtr<ID3D12Resource> real_, truth_, generated_, depth_, motion_, times_;
    ComPtr<ID3D12RootSignature> root_;
    ComPtr<ID3D12PipelineState> paint_, data_;
    ComPtr<ID3D12DescriptorHeap> heap_;
    ComPtr<ID3D12QueryHeap> queries_;
    Parameters p_;
    std::shared_ptr<FrameGenerator> generator_;
};

// Más alto, más parecidas.
double psnr(const Image& a, const Image& b) {
    double sum = 0;
    for (size_t i = 0; i < a.rgb.size(); ++i) sum += std::pow(static_cast<double>(a.rgb[i]) - b.rgb[i], 2);
    return sum == 0 ? 99 : -10 * std::log10(sum / static_cast<double>(a.rgb.size()));
}

struct Point {
    double x = 0, y = 0;
};
// Centro del objeto: lo único rojo de la escena.
Point object(const Image& i) {
    Point p;
    double n = 0;
    for (UINT y = 0; y < i.height; ++y)
        for (UINT x = 0; x < i.width; ++x) {
            const float* c = &i.rgb[(size_t(y) * i.width + x) * 3];
            if (c[0] < 0.6f || c[1] > 0.25f) continue;
            p.x += x + 0.5;
            p.y += y + 0.5;
            ++n;
        }
    return n ? Point{p.x / n, p.y / n} : Point{-1, -1};
}

void dump(const Image& i, const char* path) {
    const UINT stride = (i.width * 3 + 3) & ~3u;
    BITMAPFILEHEADER f{0x4D42, 54 + stride * i.height, 0, 0, 54};
    BITMAPINFOHEADER h{40, static_cast<LONG>(i.width), -static_cast<LONG>(i.height), 1, 24, BI_RGB, 0, 0, 0, 0, 0};
    FILE* out = nullptr;
    if (fopen_s(&out, path, "wb") || !out) return;
    fwrite(&f, 14, 1, out);
    fwrite(&h, 40, 1, out);
    std::vector<BYTE> row(stride);
    for (UINT y = 0; y < i.height; ++y) {
        for (UINT x = 0; x < i.width; ++x)
            for (UINT c = 0; c < 3; ++c) row[x * 3 + 2 - c] = static_cast<BYTE>(i.rgb[(size_t(y) * i.width + x) * 3 + c] * 255 + 0.5f);
        fwrite(row.data(), stride, 1, out);
    }
    fclose(out);
}

bool compare(const Options& o) {
    Bench bench(o);
    bench.step(0, true);
    Image before = bench.real();
    bool ok = true;
    std::printf("frame | generado vs correcto | repetir anterior | centro x: anterior, generado, correcto, actual | error\n");
    for (int n = 1; n <= 8; ++n) {
        bench.step(static_cast<float>(n), true);
        const Image now = bench.real(), truth = bench.truth(), generated = bench.generated();
        const double good = psnr(generated, truth), repeat = psnr(before, truth);
        const Point a = object(before), g = object(generated), c = object(truth), b = object(now);
        const double error = std::hypot(g.x - c.x, g.y - c.y);
        std::printf("%5d | %17.2f dB | %13.2f dB | %7.1f %7.1f %7.1f %7.1f | %.2f px\n", n, good, repeat, a.x, g.x, c.x, b.x, error);
        ok = ok && good > repeat && error < 0.1 * std::hypot(b.x - a.x, b.y - a.y);
        if (n == 5 && o.dump) {
            dump(before, "anterior.bmp");
            dump(generated, "generado.bmp");
            dump(truth, "correcto.bmp");
            dump(now, "actual.bmp");
        }
        before = now;
    }
    std::printf(ok ? "bien\n" : "MAL\n");
    return ok;
}

void measure(const Options& o) {
    Bench bench(o);
    LARGE_INTEGER f, t0, t;
    QueryPerformanceFrequency(&f);
    std::vector<double> ms;
    const Timer timer;
    QueryPerformanceCounter(&t0);
    for (int n = 0;; ++n) {
        const double value = bench.step(static_cast<float>(n % 40), false);
        QueryPerformanceCounter(&t);
        const double at = static_cast<double>(t.QuadPart - t0.QuadPart) / static_cast<double>(f.QuadPart);
        if (at > 2) ms.push_back(value);  // los primeros crean los kernels y suben el reloj
        if (at > 2 + o.seconds) break;
        if (o.fps > 0) timer.wait(static_cast<double>(n + 1) / o.fps - at);
    }
    std::sort(ms.begin(), ms.end());
    double sum = 0;
    for (double v : ms) sum += v;
    const auto at = [&](double q) { return ms[static_cast<size_t>(q * static_cast<double>(ms.size() - 1))]; };
    std::printf("%s: %zu frames, media %.2f ms, p50 %.2f, p99 %.2f, máx %.2f\n", o.fps > 0 ? "con ritmo" : "sin pausa", ms.size(),
                sum / static_cast<double>(ms.size()), at(0.5), at(0.99), ms.back());
}

}  // namespace

int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);
    Options o;
    bool timing = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const auto next = [&] { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--nvidia") o.vendor = 0x10DE;
        else if (a == "--10bits") o.format = DXGI_FORMAT_R10G10B10A2_UNORM;
        else if (a == "--debug") o.debug = true;
        else if (a == "--dump") o.dump = true;
        else if (a == "--tiempo") timing = true;
        else if (a == "--fps") o.fps = std::atof(next());
        else if (a == "--segundos") o.seconds = std::atof(next());
        else if (a == "--velocidad") o.speed = static_cast<float>(std::atof(next()));
        else {
            std::printf("no conozco %s\n", a.c_str());
            return 2;
        }
    }
    try {
        if (!XeFG::Load()) throw std::runtime_error("no cargó libxess_fg.dll: ver prueba.log");
        const auto& lib = XeFG::Library();
        std::printf("libxess_fg %u.%u.%u%s, %ux%u, datos %ux%u, %s\n", lib.major, lib.minor, lib.patch, lib.knownBuild ? "" : " (no conocida)",
                    o.width, o.height, o.inWidth, o.inHeight, o.format == DXGI_FORMAT_R10G10B10A2_UNORM ? "10 bits" : "8 bits");
        if (timing) measure(o);
        else if (!compare(o)) return 1;
        return 0;
    } catch (const std::exception& e) {
        std::printf("ERROR: %s\n", e.what());
        return 1;
    }
}
