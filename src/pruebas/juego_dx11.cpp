// Hace de juego de DirectX 11 con DLSS, para probar el plugin a través de OptiScaler (FGInput=upscaler).
//   juego_dx11.exe [--fps <n>] [--seconds <s>] [--pantalla] [--ciclos] [--carga <ms>] [--cpu <ms>] [--latencia <csv>] [--reflex]
// Va junto a OptiScaler con el nombre dxgi.dll y le habla a DLSS por las funciones NGX que OptiScaler exporta.
// Como Crysis Remastered: primero crea una salida chica, la agranda, la suelta y crea la buena.
// Con --pantalla entra y sale de pantalla completa cada dos segundos; con --ciclos cambia el tamaño cada segundo.
// --carga, --cpu, --latencia y --reflex, igual que en juego.exe. Sin límite de fps si --fps es 0.

#include "pruebas/codigo_de_frame.h"
#include "pruebas/comun.h"
#include "pruebas/reflex.h"

#include <d3d11_1.h>
#include <nvsdk_ngx.h>
#include <nvsdk_ngx_defs.h>
#include <nvsdk_ngx_params.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

// Como Crysis: así DXGI le da la pantalla a la NVIDIA aunque el monitor esté en la otra tarjeta.
extern "C" {
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

namespace {

using Clock = std::chrono::steady_clock;

constexpr DXGI_FORMAT kFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
constexpr float kBarStep = 24.0f;  // pixeles de salida por frame

struct Options {
    double fps = 60, seconds = 10;
    bool fullscreen = false, cycles = false, reflex = false;
    double gpuMs = 0, cpuMs = 0;
    std::wstring latencyFile;
};

struct Surface {
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11RenderTargetView> view;
};

template <class F>
F ngxFunction(const char* name) {
    const auto f = reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"dxgi.dll"), name)));
    if (!f) throw std::runtime_error(std::string("OptiScaler no exporta ") + name);
    return f;
}

void checkNgx(NVSDK_NGX_Result result, const char* what) {
    if (NVSDK_NGX_FAILED(result)) throw std::runtime_error(std::string(what) + " falló");
}

class Game {
public:
    explicit Game(const Options& o) : o_(o) {}

    int run() {
        createDevice();
        createWindow();
        startNgx();
        intro();
        createSwapchain(width_, height_);
        createFeature();
        if (o_.gpuMs > 0) prepareLoad();
        if (o_.reflex) reflex_.start(device_.Get(), false);
        play();
        writeLatency();
        checkNgx(ngxFunction<decltype(&NVSDK_NGX_D3D11_ReleaseFeature)>("NVSDK_NGX_D3D11_ReleaseFeature")(feature_), "ReleaseFeature");
        const HRESULT removed = device_->GetDeviceRemovedReason();
        std::printf("dispositivo al final: 0x%08lX\n", static_cast<unsigned long>(removed));
        return FAILED(removed);
    }

private:
    static LRESULT CALLBACK windowProc(HWND w, UINT m, WPARAM wp, LPARAM lp) { return m == WM_CLOSE ? 0 : DefWindowProcW(w, m, wp, lp); }

    void createDevice() {
        HR(CreateDXGIFactory1(IID_PPV_ARGS(&factory_)));
        ComPtr<IDXGIAdapter1> adapter;
        HR(factory_->EnumAdapters1(0, &adapter));
        DXGI_ADAPTER_DESC1 desc{};
        HR(adapter->GetDesc1(&desc));
        ComPtr<IDXGIOutput> output;
        std::printf("GPU del juego: %ls, pantalla: %s\n", desc.Description, adapter->EnumOutputs(0, &output) == S_OK ? "si" : "no");
        const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
        ComPtr<ID3D11DeviceContext> context;
        HR(D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, &level, 1, D3D11_SDK_VERSION, &device_, nullptr, &context));
        HR(context.As(&context_));
    }

    void createWindow() {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        width_ = static_cast<UINT>(GetSystemMetrics(SM_CXSCREEN));
        height_ = static_cast<UINT>(GetSystemMetrics(SM_CYSCREEN));
        WNDCLASSW wc{};
        wc.lpfnWndProc = windowProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"juego_dx11";
        RegisterClassW(&wc);
        window_ = CreateWindowExW(0, wc.lpszClassName, L"juego_dx11", WS_POPUP | WS_VISIBLE, 0, 0, static_cast<int>(width_), static_cast<int>(height_), nullptr, nullptr, wc.hInstance, nullptr);
        if (!window_) throw std::runtime_error("no se pudo crear la ventana");
    }

    void createSwapchain(UINT width, UINT height) {
        DXGI_SWAP_CHAIN_DESC1 d{};
        d.Width = width;
        d.Height = height;
        d.Format = kFormat;
        d.SampleDesc.Count = 1;
        d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        d.BufferCount = 2;
        d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        HR(factory_->CreateSwapChainForHwnd(device_.Get(), window_, &d, nullptr, nullptr, &swapchain_));
    }

    void intro() {
        createSwapchain(1024, 768);
        for (int i = 0; i < 30; ++i) {
            ComPtr<ID3D11Texture2D> buffer;
            HR(swapchain_->GetBuffer(0, IID_PPV_ARGS(&buffer)));
            ComPtr<ID3D11RenderTargetView> view;
            HR(device_->CreateRenderTargetView(buffer.Get(), nullptr, &view));
            const float gray[] = {0.2f, 0.2f, 0.2f, 1};
            context_->ClearRenderTargetView(view.Get(), gray);
            HR(swapchain_->Present(1, 0));
        }
        context_->ClearState();
        HR(swapchain_->ResizeBuffers(2, 1024, 768, kFormat, 0));
        swapchain_.Reset();
        context_->Flush();
    }

    void startNgx() {
        using Init = NVSDK_NGX_Result (*)(const char*, NVSDK_NGX_EngineType, const char*, const wchar_t*, ID3D11Device*, NVSDK_NGX_Version, const NVSDK_NGX_FeatureCommonInfo*);
        checkNgx(ngxFunction<Init>("NVSDK_NGX_D3D11_Init_ProjectID")("a0f57b54-1daf-4934-90ae-c4035c19df04", NVSDK_NGX_ENGINE_TYPE_CUSTOM, "1.0", L".", device_.Get(), NVSDK_NGX_Version_API, nullptr), "Init");
        checkNgx(ngxFunction<decltype(&NVSDK_NGX_D3D11_GetCapabilityParameters)>("NVSDK_NGX_D3D11_GetCapabilityParameters")(&parameters_), "GetCapabilityParameters");
        int available = 0;
        parameters_->Get(NVSDK_NGX_Parameter_SuperSampling_Available, &available);
        std::printf("DLSS disponible: %d\n", available);
        evaluate_ = ngxFunction<Evaluate>("NVSDK_NGX_D3D11_EvaluateFeature");
    }

    Surface surface(UINT width, UINT height, DXGI_FORMAT format, UINT extra = 0) {
        D3D11_TEXTURE2D_DESC d{};
        d.Width = width;
        d.Height = height;
        d.MipLevels = d.ArraySize = 1;
        d.Format = format;
        d.SampleDesc.Count = 1;
        d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE | extra;
        Surface s;
        HR(device_->CreateTexture2D(&d, nullptr, &s.texture));
        HR(device_->CreateRenderTargetView(s.texture.Get(), nullptr, &s.view));
        return s;
    }

    void createFeature() {
        color_ = surface(width_ / 2, height_ / 2, DXGI_FORMAT_R16G16B16A16_FLOAT);
        depth_ = surface(width_ / 2, height_ / 2, DXGI_FORMAT_R32_FLOAT);
        motion_ = surface(width_ / 2, height_ / 2, DXGI_FORMAT_R16G16_FLOAT);
        output_ = surface(width_, height_, kFormat, D3D11_BIND_UNORDERED_ACCESS);

        parameters_->Set(NVSDK_NGX_Parameter_CreationNodeMask, 1u);
        parameters_->Set(NVSDK_NGX_Parameter_VisibilityNodeMask, 1u);
        parameters_->Set(NVSDK_NGX_Parameter_Width, width_ / 2);
        parameters_->Set(NVSDK_NGX_Parameter_Height, height_ / 2);
        parameters_->Set(NVSDK_NGX_Parameter_OutWidth, width_);
        parameters_->Set(NVSDK_NGX_Parameter_OutHeight, height_);
        parameters_->Set(NVSDK_NGX_Parameter_PerfQualityValue, static_cast<int>(NVSDK_NGX_PerfQuality_Value_MaxPerf));
        parameters_->Set(NVSDK_NGX_Parameter_DLSS_Feature_Create_Flags, static_cast<int>(NVSDK_NGX_DLSS_Feature_Flags_MVLowRes | NVSDK_NGX_DLSS_Feature_Flags_DepthInverted | NVSDK_NGX_DLSS_Feature_Flags_AutoExposure));
        checkNgx(ngxFunction<decltype(&NVSDK_NGX_D3D11_CreateFeature)>("NVSDK_NGX_D3D11_CreateFeature")(context_.Get(), NVSDK_NGX_Feature_SuperSampling, parameters_, &feature_), "CreateFeature");
    }

    static void rect(ID3D11DeviceContext1* c, ID3D11View* view, float x, float y, float w, float h, float r, float g, float b) {
        const float value[] = {r, g, b, 1};
        const D3D11_RECT area = {static_cast<LONG>(x), static_cast<LONG>(y), static_cast<LONG>(x + w), static_cast<LONG>(y + h)};
        c->ClearView(view, value, &area, 1);
    }

    // Una barra que cruza un fondo a cuadros quieto. Los vectores van en pixeles de render, del frame actual al anterior.
    void drawScene() {
        const float w = static_cast<float>(width_ / 2), h = static_cast<float>(height_ / 2), step = kBarStep / 2, bar = 80;
        const float previous = bar_;
        bar_ += step;
        if (bar_ > w) bar_ = -8 * step;  // siempre en múltiplos del paso
        const float farDepth[] = {0.05f, 0, 0, 0}, still[] = {0, 0, 0, 0}, sky[] = {0.12f, 0.16f, 0.22f, 1};
        context_->ClearRenderTargetView(color_.view.Get(), sky);
        for (float y = 0; y < h; y += 80)
            for (float x = 0; x < w; x += 160) rect(context_.Get(), color_.view.Get(), x + (static_cast<int>(y / 80) % 2) * 80.0f, y, 80, 80, 0.25f, 0.3f, 0.38f);
        rect(context_.Get(), color_.view.Get(), bar_, h * 0.2f, bar, h * 0.6f, 1, 0.55f, 0.1f);
        context_->ClearRenderTargetView(depth_.view.Get(), farDepth);
        rect(context_.Get(), depth_.view.Get(), bar_, h * 0.2f, bar, h * 0.6f, 0.8f, 0, 0);
        context_->ClearRenderTargetView(motion_.view.Get(), still);
        rect(context_.Get(), motion_.view.Get(), bar_, h * 0.2f, bar, h * 0.6f, previous - bar_, 0, 0);
    }

    void upscale() {
        parameters_->Set(NVSDK_NGX_Parameter_Color, color_.texture.Get());
        parameters_->Set(NVSDK_NGX_Parameter_Depth, depth_.texture.Get());
        parameters_->Set(NVSDK_NGX_Parameter_MotionVectors, motion_.texture.Get());
        parameters_->Set(NVSDK_NGX_Parameter_Output, output_.texture.Get());
        parameters_->Set(NVSDK_NGX_Parameter_Jitter_Offset_X, 0.0f);
        parameters_->Set(NVSDK_NGX_Parameter_Jitter_Offset_Y, 0.0f);
        parameters_->Set(NVSDK_NGX_Parameter_MV_Scale_X, 1.0f);
        parameters_->Set(NVSDK_NGX_Parameter_MV_Scale_Y, 1.0f);
        parameters_->Set(NVSDK_NGX_Parameter_Reset, 0);
        parameters_->Set(NVSDK_NGX_Parameter_DLSS_Render_Subrect_Dimensions_Width, width_ / 2);
        parameters_->Set(NVSDK_NGX_Parameter_DLSS_Render_Subrect_Dimensions_Height, height_ / 2);
        checkNgx(evaluate_(context_.Get(), feature_, parameters_, nullptr), "EvaluateFeature");
    }

    void present() {
        ComPtr<ID3D11Texture2D> buffer;
        HR(swapchain_->GetBuffer(0, IID_PPV_ARGS(&buffer)));
        D3D11_TEXTURE2D_DESC d{};
        buffer->GetDesc(&d);
        const D3D11_BOX box = {0, 0, 0, std::min(d.Width, width_), std::min(d.Height, height_), 1};
        context_->CopySubresourceRegion(buffer.Get(), 0, 0, 0, 0, output_.texture.Get(), 0, &box);
        ComPtr<ID3D11RenderTargetView> view;
        HR(device_->CreateRenderTargetView(buffer.Get(), nullptr, &view));
        rect(context_.Get(), view.Get(), 60, 60, 400, 40, 0.1f, 0.9f, 0.3f);  // la interfaz
        if (!o_.latencyFile.empty()) {
            const float black[] = {0, 0, 0, 1}, white[] = {1, 1, 1, 1};
            const RECT area = FrameCode::area();
            const auto cells = FrameCode::white(static_cast<unsigned>(frameId_ % FrameCode::kCount));
            context_->ClearView(view.Get(), black, &area, 1);
            context_->ClearView(view.Get(), white, cells.data(), static_cast<UINT>(cells.size()));
        }
        view.Reset();
        buffer.Reset();
        reflex_.mark(RENDERSUBMIT_END, frameId_);
        reflex_.mark(PRESENT_START, frameId_);
        HR(swapchain_->Present(0, 0));
        reflex_.mark(PRESENT_END, frameId_);
    }

    // Desde aquí cuenta la latencia: es cuando un juego lee el ratón.
    void beginFrame() {
        reflex_.sleep();
        reflex_.mark(SIMULATION_START, ++frameId_);
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        started_.push_back(now.QuadPart);
        const auto start = Clock::now();
        while (Clock::now() - start < std::chrono::duration<double, std::milli>(o_.cpuMs)) YieldProcessor();
        reflex_.mark(SIMULATION_END, frameId_);
        reflex_.mark(RENDERSUBMIT_START, frameId_);
    }

    void writeLatency() {
        if (o_.latencyFile.empty()) return;
        FILE* file = nullptr;
        if (_wfopen_s(&file, o_.latencyFile.c_str(), L"w") || !file) throw std::runtime_error("no se pudo escribir el CSV");
        LARGE_INTEGER frequency;
        QueryPerformanceFrequency(&frequency);
        std::fprintf(file, "frame,ms\n");
        for (std::size_t i = 0; i < started_.size(); ++i) std::fprintf(file, "%zu,%.4f\n", i + 1, static_cast<double>(started_[i]) * 1000 / static_cast<double>(frequency.QuadPart));
        std::fclose(file);
    }

    // Trabajo para la GPU del juego: copias entre dos texturas suyas, tantas como quepan en gpuMs.
    void prepareLoad() {
        for (auto& s : load_) s = surface(3440, 1440, DXGI_FORMAT_R16G16B16A16_FLOAT);
        const D3D11_QUERY_DESC d = {D3D11_QUERY_EVENT, 0};
        ComPtr<ID3D11Query> done;
        HR(device_->CreateQuery(&d, &done));
        double perCopy = 0;
        for (int round = 0; round < 20; ++round) {  // las primeras suben el reloj de la GPU
            const auto start = Clock::now();
            for (int i = 0; i < 200; ++i) context_->CopyResource(load_[1].texture.Get(), load_[0].texture.Get());
            context_->End(done.Get());
            while (context_->GetData(done.Get(), nullptr, 0, 0) == S_FALSE) YieldProcessor();
            perCopy = std::chrono::duration<double, std::milli>(Clock::now() - start).count() / 200;
        }
        copies_ = static_cast<UINT>(o_.gpuMs / perCopy);
        std::printf("carga de %.1f ms: %u copias de %.3f ms\n", o_.gpuMs, copies_, perCopy);
    }

    static void pump() {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
    }

    void play() {
        const auto start = Clock::now();
        const auto elapsed = [&] { return std::chrono::duration<double>(Clock::now() - start).count(); };
        unsigned frames = 0, second = 0;
        while (elapsed() < o_.seconds) {
            pump();
            if (const auto s = static_cast<unsigned>(elapsed()); s != second) {
                second = s;
                if (o_.fullscreen && s % 2 == 0) std::printf("pantalla completa %u: 0x%08lX\n", s / 2 % 2, static_cast<unsigned long>(swapchain_->SetFullscreenState(s / 2 % 2, nullptr)));
                if (o_.cycles || o_.fullscreen) {
                    context_->ClearState();
                    context_->Flush();
                    const bool reduced = o_.cycles && s % 2;
                    HR(swapchain_->ResizeBuffers(2, reduced ? 1280 : width_, reduced ? 720 : height_, kFormat, 0));
                }
            }
            beginFrame();
            for (UINT i = 0; i < copies_; ++i) context_->CopyResource(load_[1].texture.Get(), load_[0].texture.Get());
            drawScene();
            upscale();
            present();
            ++frames;
            if (o_.fps > 0) std::this_thread::sleep_until(start + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(frames / o_.fps)));
        }
        if (o_.fullscreen) swapchain_->SetFullscreenState(FALSE, nullptr);
        std::printf("%u frames, %.1f fps\n", frames, frames / elapsed());
    }

    using Evaluate = NVSDK_NGX_Result (*)(ID3D11DeviceContext*, const NVSDK_NGX_Handle*, const NVSDK_NGX_Parameter*, PFN_NVSDK_NGX_ProgressCallback);

    Options o_;
    HWND window_ = nullptr;
    UINT width_ = 0, height_ = 0;
    float bar_ = 0;
    ComPtr<IDXGIFactory2> factory_;
    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext1> context_;
    ComPtr<IDXGISwapChain1> swapchain_;
    Surface color_, depth_, motion_, output_, load_[2];
    UINT copies_ = 0;
    UINT64 frameId_ = 0;
    std::vector<LONGLONG> started_;
    ReflexGame reflex_;
    NVSDK_NGX_Parameter* parameters_ = nullptr;
    NVSDK_NGX_Handle* feature_ = nullptr;
    Evaluate evaluate_ = nullptr;
};

}  // namespace

int wmain(int argc, wchar_t** argv) try {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::wstring a = argv[i];
        if (a == L"--pantalla") o.fullscreen = true;
        else if (a == L"--ciclos") o.cycles = true;
        else if (a == L"--reflex") o.reflex = true;
        else if (a == L"--carga" && i + 1 < argc) o.gpuMs = _wtof(argv[++i]);
        else if (a == L"--cpu" && i + 1 < argc) o.cpuMs = _wtof(argv[++i]);
        else if (a == L"--latencia" && i + 1 < argc) o.latencyFile = argv[++i];
        else if (a == L"--fps" && i + 1 < argc) o.fps = _wtof(argv[++i]);
        else if (a == L"--seconds" && i + 1 < argc) o.seconds = _wtof(argv[++i]);
        else throw std::runtime_error("opción desconocida");
    }
    return Game(o).run();
} catch (const std::exception& e) {
    std::printf("ERROR: %s\n", e.what());
    return 1;
}
