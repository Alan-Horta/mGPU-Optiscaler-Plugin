// Hace de juego: dibuja en la NVIDIA y presenta en la swapchain que le den.
//   juego.exe [--plugin <dll>] [--dll <dll>] [--debug] [--vsync] [--waitable] [--ciclos] [--pantalla] [--hilo] [--grande] [--10bits] [--sonda] [--overlay] [--streamline <carpeta>] [--datos] [--menu] [--multi <2 a 6>] [--generador <0 XeFG, 1 FSR 3, 2 HelixSR>] [--limite] [--prueba-velocidad] [--por-optiscaler] [--fg-del-juego] [--salida <fps>] [--antes] [--varia] [--latencia <csv>] [--reflex] [--boost] [--carga <ms>] [--shader] [--cpu <ms>] [--fps <n>] [--seconds <s>]
// Con --dll carga antes otra DLL, en el orden dado, como el overlay de Steam u OptiScaler.
// Con --plugin llama a la interfaz ffx sin OptiScaler. Con --ciclos cambia el tamaño cada segundo
// y recrea la swapchain cada tres. Con --pantalla entra y sale de pantalla completa cada segundo y
// ajusta los buffers desde WM_SIZE; con --hilo dibuja en otro hilo, como muchos juegos.
// Con --datos entrega profundidad y vectores como OptiScaler, y cambia su tamaño cada segundo.
// Con --nativo la profundidad y los vectores van a la resolución de la pantalla.
// Con --hudless entrega además la imagen sin interfaz, menos en uno de cada 50 frames.
// Con --menu hace del menú de OptiScaler y cambia ajustes en marcha; con --prueba-velocidad corre la de dlssg-to-xefg, detrás de "Show advanced".
// --multi es el multiplicador; con --limite corre la prueba de límite de fps.
// Con --por-optiscaler la salida la crea OptiScaler y al plugin solo se le entregan los datos.
// Con --fg-del-juego usa FSR FG como un juego y OptiScaler (FGInput=fsrfg) le pasa todo al plugin; --plugin es la DLL de AMD.
// --fps limita al juego después de su Present y, con --antes, antes. --salida limita lo que sale a pantalla, como RTSS o el driver.
// Con --varia cada frame tarda distinto.
// Con --latencia pinta el número de cada frame y anota cuándo empezó; lector_pantalla.exe lo busca en la pantalla.
// Con --reflex habla Reflex como un juego; con --boost, en "On + Boost". --carga y --cpu son los milisegundos de trabajo por frame en su GPU y su CPU. La carga son copias; con --shader, cómputo, más parecido a un juego.
// Con --vaiven <ms> la carga brinca cada 2 s entre --carga y ese valor; con --temblor <%> cambia al azar en cada frame.
// Con --tuberia la lógica va en su hilo, un frame adelante del que dibuja; --cpu cuesta en cada uno.
// Con --streamline crea su fábrica y su GPU a través del Streamline de un juego (la carpeta de sus sl.*.dll).
// Con --overlay se engancha a media corrida un overlay como el de Rockstar, que usa la primera cola que ve trabajar.
// Con --sonda crea a media corrida una swapchain aparte, como REFramework. Sin límite de fps si --fps es 0.

#include "pruebas/carga_shader.h"
#include <condition_variable>
#include <mutex>
#include <thread>
#include "pruebas/codigo_de_frame.h"
#include "pruebas/comun.h"
#include "pruebas/menu_falso.h"
#include "pruebas/overlay_falso.h"
#include "pruebas/streamline_real.h"
#include "pruebas/reflex.h"

// juego_agility.exe es este mismo, con el D3D12Core.dll que se ponga en su carpeta D3D12, como hacen los juegos.
#ifdef AGILITY
extern "C" __declspec(dllexport) const unsigned D3D12SDKVersion = AGILITY;
extern "C" __declspec(dllexport) const char* D3D12SDKPath = ".\\D3D12\\";
#endif

#include <ffx_api.h>
#include <dx12/ffx_api_dx12.h>
#include <ffx_framegeneration.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cwchar>
#include <thread>
#include <vector>

// Pide alto rendimiento, como los juegos: hace que DXGI atribuya las pantallas a la NVIDIA.
extern "C" {
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

namespace {

struct Options {
    std::wstring plugin;
    bool debug = false, vsync = false, waitable = false, cycles = false, big = false, fullscreen = false, thread = false, tenBits = false, probe = false, overlay = false, inputs = false, viaOptiScaler = false, menu = false, speedTest = false,  limitTest = false, gameFg = false, hudless = false, corner = false;
    UINT vendor = 0x10DE;  // la GPU del juego
    unsigned multiplier = 0;  // 0 deja el de siempre
    bool lowLatency = false;
    int network = 0;  // NetworkDetail
    int generator = 0;  // GeneratorKind
    bool experimental = false;  // el monitor en la GPU del juego
    double fps = 60.0, seconds = 10.0, outputFps = 0;
    double gpuMs = 0, cpuMs = 0;
    bool shaderLoad = false;
    UINT pieces = 1, passes = 0;
    bool fixedInputs = false;
    std::wstring latencyFile;
    std::wstring streamline;  // carpeta
    bool reflex = false, boost = false;
    bool limitBefore = false, varies = false, drifts = false;
    double otherGpuMs = 0.0, jitter = 0.0;
    bool pipelined = false, nativeInputs = false;
};

constexpr UINT kInFlight = 2;

struct Resizer {
    virtual void onSize(UINT width, UINT height) = 0;
};

LRESULT CALLBACK windowProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_CLOSE) return 0;
    if (m == WM_SIZE && wp != SIZE_MINIMIZED) {
        if (auto* r = reinterpret_cast<Resizer*>(GetWindowLongPtrW(w, GWLP_USERDATA))) r->onSize(LOWORD(lp), HIWORD(lp));
    }
    return DefWindowProcW(w, m, wp, lp);
}

struct Plugin {
    PfnFfxCreateContext create = nullptr;
    PfnFfxDestroyContext destroy = nullptr;
    PfnFfxDispatch dispatch = nullptr;
    PfnFfxConfigure configure = nullptr;
    ffxContext context = nullptr;
    HMODULE dll = nullptr;

    void load(const std::wstring& path) {
        dll = LoadLibraryW(path.c_str());
        if (!dll) throw std::runtime_error("no se pudo cargar el plugin");
        create = reinterpret_cast<PfnFfxCreateContext>(reinterpret_cast<void*>(GetProcAddress(dll, "ffxCreateContext")));
        destroy = reinterpret_cast<PfnFfxDestroyContext>(reinterpret_cast<void*>(GetProcAddress(dll, "ffxDestroyContext")));
        dispatch = reinterpret_cast<PfnFfxDispatch>(reinterpret_cast<void*>(GetProcAddress(dll, "ffxDispatch")));
        configure = reinterpret_cast<PfnFfxConfigure>(reinterpret_cast<void*>(GetProcAddress(dll, "ffxConfigure")));
        if (!create || !destroy || !dispatch || !configure) throw std::runtime_error("faltan funciones en el plugin");
    }
};

// Un limitador que frena la salida, como RTSS o el del driver: espera dentro del Present de DXGI, venga de quien venga.
struct OutputLimiter {
    using Present = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
    static inline Present original = nullptr;
    static inline double interval = 0;
    static inline std::chrono::steady_clock::time_point next{};

    static HRESULT STDMETHODCALLTYPE present(IDXGISwapChain* s, UINT sync, UINT flags) {
        const auto now = std::chrono::steady_clock::now();
        const auto step = std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(interval));
        next = std::max(now, next + step);
        while (std::chrono::steady_clock::now() < next) YieldProcessor();
        return original(s, sync, flags);
    }
    // Todas las swapchains de DXGI comparten la tabla de funciones.
    static void install(IDXGISwapChain* any, double fps) {
        void** const slot = &(*reinterpret_cast<void***>(any))[8];
        interval = 1 / fps;
        original = reinterpret_cast<Present>(*slot);
        DWORD old = 0;
        if (!VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &old)) throw std::runtime_error("no se pudo poner el limitador");
        *slot = reinterpret_cast<void*>(&present);
        VirtualProtect(slot, sizeof(*slot), old, &old);
    }
};

class Game : public Resizer {
public:
    explicit Game(const Options& o) : o_(o) {
        if (o.big) width_ = 3440, height_ = 1440, x_ = y_ = 0;
    }

    int run() {
        create();
        if (o_.fullscreen) SetWindowLongPtrW(window_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(static_cast<Resizer*>(this)));
        if (!o_.thread) return play();
        std::atomic<int> result = -1;
        std::thread player([&] {
            try {
                result = play();
            } catch (const std::exception& e) {
                std::printf("ERROR: %s\n", e.what());
                result = 1;
            }
        });
        while (result < 0) {
            MsgWaitForMultipleObjects(0, nullptr, FALSE, 10, QS_ALLINPUT);
            pump();
        }
        player.join();
        return result;
    }

    void onSize(UINT w, UINT h) override {
        if (!w || !h || !swapchain_) return;
        DXGI_SWAP_CHAIN_DESC1 d{};
        swapchain_->GetDesc1(&d);  // desde el hilo de la ventana, aunque el otro esté cambiando de modo
        if (o_.thread) wantedSize_ = (static_cast<UINT64>(w) << 32) | h;
        else {
            idle();
            HR(swapchain_->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, flags()));
        }
    }

private:
    using Clock = std::chrono::steady_clock;
    void waitUntil(Clock::time_point when) {
        const auto left = std::chrono::duration_cast<std::chrono::nanoseconds>(when - Clock::now()).count();
        if (left > 1'000'000) {
            LARGE_INTEGER due;
            due.QuadPart = -(left - 1'000'000) / 100;
            SetWaitableTimer(timer_, &due, 0, nullptr, nullptr, FALSE);
            WaitForSingleObject(timer_, INFINITE);
        }
        while (Clock::now() < when) YieldProcessor();
    }
    static void pump() {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    int play() {
        const auto start = Clock::now();
        auto last = start;
        const auto elapsed = [&] { return std::chrono::duration<double>(Clock::now() - start).count(); };
        UINT frames = 0, second = 0;
        for (double t = 0.0; t < o_.seconds; t = elapsed()) {
            if (!o_.thread) pump();
            if (const UINT s = static_cast<UINT>(t); o_.fullscreen && s != second) {
                second = s;
                const HRESULT hr = swapchain_->SetFullscreenState(s % 2, nullptr);
                std::printf("pantalla completa %u -> 0x%08lX\n", s % 2, static_cast<unsigned long>(hr));
                BOOL on = FALSE;
                HR(swapchain_->GetFullscreenState(&on, nullptr));
                full_ = on;
                // Tras cambiar de modo siempre hay que ajustar los buffers, aunque no cambie el tamaño.
                idle();
                HR(swapchain_->ResizeBuffers(0, 0, 0, DXGI_FORMAT_UNKNOWN, flags()));
                expected_ = 0;
            }
            if (const UINT64 size = wantedSize_.exchange(0)) {
                idle();
                HR(swapchain_->ResizeBuffers(0, static_cast<UINT>(size >> 32), static_cast<UINT>(size), DXGI_FORMAT_UNKNOWN, flags()));
                expected_ = 0;
            }
            if (const UINT s = static_cast<UINT>(t); o_.cycles && s != second) {
                second = s;
                if (s % 3 == 0) recreate();
                else resize(s % 2 ? 1024 : width_, s % 2 ? 576 : height_);
            }
            if (waitable_ && WaitForSingleObject(waitable_, 1000) != WAIT_OBJECT_0) ++timeouts_;
            if (o_.pipelined) {
                takeSimulated();
            } else {
                reflex_.sleep();
                beginFrame();
            }
            draw(t);
            if (o_.inputs) sendInputs(static_cast<UINT>(t));
            shownBar_ = bar_;
            menu_.draw(t);
            const auto due = [&] { return start + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(frames / o_.fps)); };
            // Un juego de verdad: cada frame le cuesta distinto, hasta 25 % más o menos, y no recupera lo perdido.
            const auto ownTime = Clock::now() + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>((o_.drifts ? 1 + 0.25 * std::sin(t * 1.5708) : 0.75 + (frames * 7919 % 100) / 200.0) / o_.fps));
            if (o_.fps > 0.0 && o_.limitBefore) waitUntil(due());
            reflex_.mark(RENDERSUBMIT_END, frameId_);
            reflex_.mark(PRESENT_START, frameId_);
            if (o_.overlay && !streamline_.on()) overlay_.onPresent(device_.Get(), queue_.Get());
            if (const HRESULT hr = swapchain_->Present(o_.vsync ? 1 : 0, o_.vsync || full_ ? 0 : DXGI_PRESENT_ALLOW_TEARING); FAILED(hr)) {
                std::printf("en el frame %u, segundo %.2f: juego 0x%08lX, otra 0x%08lX\n", frames, elapsed(), static_cast<unsigned long>(device_->GetDeviceRemovedReason()),
                            static_cast<unsigned long>(other_ ? other_->GetDeviceRemovedReason() : S_OK));
                reportErrors(device_.Get(), "GPU del juego");
                reportErrors(other_.Get(), "GPU que presenta");
                HR(hr);
            }
            reflex_.mark(PRESENT_END, frameId_);
            expected_ = (expected_ + 1) % 2;
            HR(device_->GetDeviceRemovedReason());
            if (++frames == 60 && o_.probe) probe();
            if (frames == 60 && o_.overlay) {
                if (streamline_.on()) overlay_.installOnPresent(queue_.Get(), swapchain_.Get());
                else overlay_.install(queue_.Get());
            }
            if (o_.fps > 0.0 && !o_.limitBefore) waitUntil(o_.varies ? ownTime : due());
            const auto now = Clock::now();
            if (frames > 60) worst_ = std::max(worst_, std::chrono::duration<double, std::milli>(now - last).count());
            last = now;
        }
        std::printf("%u frames, %.1f fps, frame más largo %.1f ms, %u esperas agotadas\n", frames, frames / elapsed(), worst_, timeouts_);
        menu_.print();
        if (simulation_.joinable()) {
            simulation_.request_stop();
            simulation_.join();
        }
        writeLatency();
        release();
        const size_t bad = reportErrors(device_.Get(), "GPU del juego") + reportErrors(other_.Get(), "GPU que presenta");
        const bool overlayFailed = o_.overlay && !overlay_.print();
        return bad || timeouts_ || overlayFailed ? 1 : 0;
    }

    // Como REFramework: crea y suelta una swapchain de composición propia con el juego ya presentando.
    void probe() {
        ComPtr<IDXGIFactory4> factory;
        HR(CreateDXGIFactory(IID_PPV_ARGS(&factory)));
        ComPtr<ID3D12CommandQueue> queue;
        D3D12_COMMAND_QUEUE_DESC qd{};
        HR(device_->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue)));
        DXGI_SWAP_CHAIN_DESC1 d{};
        d.Width = d.Height = 1;
        d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        d.SampleDesc.Count = 1;
        d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        d.BufferCount = 2;
        d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        d.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
        ComPtr<IDXGISwapChain1> sc;
        HR(factory->CreateSwapChainForComposition(queue.Get(), &d, nullptr, &sc));
        std::printf("sonda creada\n");
    }

    void create() {
        if (o_.debug) {
            ComPtr<ID3D12Debug> debug;
            HR(D3D12GetDebugInterface(IID_PPV_ARGS(&debug)));
            debug->EnableDebugLayer();
        }
        if (!o_.streamline.empty()) streamline_.start(o_.streamline);
        HR(streamline_.on() ? streamline_.createFactory(&factory_) : CreateDXGIFactory2(0, IID_PPV_ARGS(&factory_)));
        ComPtr<IDXGIAdapter1> adapter;
        for (UINT i = 0; factory_->EnumAdapters1(i, &adapter) == S_OK; ++i) {
            DXGI_ADAPTER_DESC1 d{};
            HR(adapter->GetDesc1(&d));
            if (d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;
            auto& device = d.VendorId == o_.vendor ? device_ : other_;
            // La otra solo se abre para leer los errores que deje el plugin.
            if (!device && d.VendorId == o_.vendor && streamline_.on()) HR(streamline_.createDevice(adapter.Get(), &device));
            if (!device && (d.VendorId == o_.vendor || o_.debug)) HR(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device)));
        }
        if (o_.debug) traceErrors(device_.Get()), traceErrors(other_.Get());
        if (!device_) throw std::runtime_error("no hay GPU de esa marca para el juego");
        D3D12_COMMAND_QUEUE_DESC qd{};
        HR(device_->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue_)));
        HR(device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_)));
        for (UINT i = 0; i < kInFlight; ++i) HR(device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocators_[i])));
        HR(device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocators_[0].Get(), nullptr, IID_PPV_ARGS(&list_)));
        HR(list_->Close());
        D3D12_DESCRIPTOR_HEAP_DESC hd{};
        hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        hd.NumDescriptors = 1;
        HR(device_->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heap_)));

        WNDCLASSW wc{};
        wc.lpfnWndProc = windowProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"juego006";
        RegisterClassW(&wc);
        window_ = CreateWindowExW(0, wc.lpszClassName, L"juego006", WS_POPUP | WS_VISIBLE, x_, y_, static_cast<int>(width_), static_cast<int>(height_), nullptr, nullptr,
                                  wc.hInstance, nullptr);
        if (!window_) throw std::runtime_error("CreateWindow falló");
        if (!o_.plugin.empty()) plugin_.load(o_.plugin);
        if (o_.menu || o_.multiplier || o_.lowLatency || o_.network || o_.generator || o_.experimental) menu_.load(plugin_.dll, o_.limitTest ? FakeMenu::Mode::LimitTest : o_.speedTest ? FakeMenu::Mode::SpeedTest : o_.menu ? FakeMenu::Mode::Settings : FakeMenu::Mode::Still, o_.multiplier ? static_cast<int>(o_.multiplier) : 2, o_.lowLatency, o_.network, o_.generator, o_.experimental);
        if (o_.gpuMs > 0) prepareLoad();
        if (o_.reflex) reflex_.start(device_.Get(), o_.boost);
        started_.reserve(1 << 16);
        if (o_.outputFps > 0) limitOutput();
        createSwapChain();
    }

    void limitOutput() {
        ComPtr<IDXGIFactory2> factory;
        HR(factory_.As(&factory));
        DXGI_SWAP_CHAIN_DESC1 d{};
        d.Width = d.Height = 16;
        d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        d.SampleDesc.Count = 1;
        d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        d.BufferCount = 2;
        d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        ComPtr<IDXGISwapChain1> any;
        HR(factory->CreateSwapChainForComposition(queue_.Get(), &d, nullptr, &any));
        OutputLimiter::install(any.Get(), o_.outputFps);
    }
    void createSwapChain() {
        DXGI_SWAP_CHAIN_DESC1 d{};
        d.Width = width_;
        d.Height = height_;
        d.Format = o_.tenBits ? DXGI_FORMAT_R10G10B10A2_UNORM : DXGI_FORMAT_R8G8B8A8_UNORM;
        d.SampleDesc.Count = 1;
        d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        d.BufferCount = 2;
        d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        d.Flags = flags();
        if (plugin_.create && !o_.viaOptiScaler) {
            ComPtr<IDXGISwapChain4> sc;
            ffxCreateContextDescFrameGenerationSwapChainForHwndDX12 c{};
            c.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATIONSWAPCHAIN_FOR_HWND_DX12;
            c.swapchain = sc.GetAddressOf();
            c.hwnd = window_;
            c.desc = &d;
            c.dxgiFactory = factory_.Get();
            c.gameQueue = queue_.Get();
            if (plugin_.create(&plugin_.context, &c.header, nullptr) != FFX_API_RETURN_OK) {
                menu_.show();  // lo que vería el usuario
                throw std::runtime_error("el plugin no creó la salida");
            }
            HR(sc.As(&swapchain_));
        } else {
            ComPtr<IDXGISwapChain1> sc;
            HR(factory_->CreateSwapChainForHwnd(queue_.Get(), window_, &d, nullptr, nullptr, &sc));
            HR(sc.As(&swapchain_));
            if (o_.gameFg) createGameFg(d);
        }
        if (o_.waitable) waitable_ = swapchain_->GetFrameLatencyWaitableObject();
        overlay_.follow(swapchain_.Get());
    }
    // Como un juego con FSR FG: OptiScaler atiende estas llamadas y se las pasa al plugin.
    void createGameFg(const DXGI_SWAP_CHAIN_DESC1& d) {
        ffxCreateBackendDX12Desc backend{};
        backend.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_DX12;
        backend.device = device_.Get();
        ffxCreateContextDescFrameGeneration c{};
        c.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION;
        c.header.pNext = &backend.header;
        c.displaySize = c.maxRenderSize = {d.Width, d.Height};
        c.backBufferFormat = ffxApiGetSurfaceFormatDX12(d.Format);
        if (plugin_.create(&plugin_.context, &c.header, nullptr) != FFX_API_RETURN_OK) throw std::runtime_error("OptiScaler no aceptó la generación del juego");
    }
    UINT flags() const {
        return DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING | (o_.waitable ? static_cast<UINT>(DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT) : 0u);
    }
    void idle() {
        HR(queue_->Signal(fence_.Get(), ++value_));
        HR(fence_->SetEventOnCompletion(value_, nullptr));
    }
    void release() {
        if (o_.fullscreen) swapchain_->SetFullscreenState(FALSE, nullptr);
        idle();
        if (waitable_) CloseHandle(waitable_);
        waitable_ = nullptr;
        // Con el plugin directo, una vez se cierra antes que la referencia del juego y otra después.
        if (plugin_.context && ++releases_ % 2) plugin_.destroy(&plugin_.context, nullptr);
        swapchain_.Reset();
        if (plugin_.context) plugin_.destroy(&plugin_.context, nullptr);
    }
    void recreate() {
        release();
        createSwapChain();
    }
    void resize(UINT w, UINT h) {
        idle();
        SetWindowPos(window_, nullptr, x_, y_, static_cast<int>(w), static_cast<int>(h), SWP_NOZORDER);
        overlay_.forget();
        HR(swapchain_->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, flags()));
    }

    struct InputSet {
        ComPtr<ID3D12Resource> depth, motion, hudless;
        ComPtr<ID3D12CommandAllocator> allocator;
        ComPtr<ID3D12GraphicsCommandList> list;
        UINT64 usedAt = 0;
    };

    // Lo que hace OptiScaler justo antes de Present: una lista propia, en la cola del juego.
    void sendInputs(UINT second) {
        const UINT frame = inputFrame_++ % kInFlight;
        InputSet& s = inputSets_[frame];
        if (s.usedAt) HR(fence_->SetEventOnCompletion(s.usedAt, nullptr));
        // Unas veces la mitad de la pantalla y otras un tercio, como con resolución dinámica.
        const UINT divisor = o_.nativeInputs ? 1 : o_.fixedInputs ? 2 : 2 + second % 2;
        DXGI_SWAP_CHAIN_DESC1 d{};
        HR(swapchain_->GetDesc1(&d));
        const UINT w = d.Width / divisor, h = d.Height / divisor;
        const UINT textureW = o_.corner ? d.Width : w, textureH = o_.corner ? d.Height : h;
        if (!s.depth || s.depth->GetDesc().Width != textureW || s.depth->GetDesc().Height != textureH) {
            s.depth = inputTexture(o_.corner ? DXGI_FORMAT_R16_FLOAT : DXGI_FORMAT_R32G8X24_TYPELESS, textureW, textureH);
            s.motion = inputTexture(DXGI_FORMAT_R16G16_FLOAT, textureW, textureH);
        }
        if (!s.list) {
            HR(device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&s.allocator)));
            HR(device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, s.allocator.Get(), nullptr, IID_PPV_ARGS(&s.list)));
            HR(s.list->Close());
        }
        HR(s.allocator->Reset());
        HR(s.list->Reset(s.allocator.Get(), nullptr));
        fillInputs(s, frame, d.Width, w, h);
        const bool hudless = o_.hudless && inputFrame_ % 50 != 0;  // un juego puede no darla en algún frame
        if (hudless) copyHudless(s, d);
        if (o_.gameFg || o_.hudless) {
            ffxConfigureDescFrameGeneration c{};
            c.header.type = FFX_API_CONFIGURE_DESC_TYPE_FRAMEGENERATION;
            c.swapChain = swapchain_.Get();
            c.frameGenerationEnabled = true;
            c.generationRect = {0, 0, static_cast<int32_t>(d.Width), static_cast<int32_t>(d.Height)};
            c.frameID = inputFrame_;
            if (hudless) c.HUDLessColor = ffxApiGetResourceDX12(s.hudless.Get(), FFX_API_RESOURCE_STATE_COMPUTE_READ);
            plugin_.configure(&plugin_.context, &c.header);
        }
        ffxDispatchDescFrameGenerationPrepare p{};
        p.header.type = FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE;
        p.frameID = inputFrame_;
        p.commandList = s.list.Get();
        p.renderSize = {w, h};
        p.cameraNear = 0.1f;
        p.cameraFar = 1000.0f;
        p.cameraFovAngleVertical = 1.0f;
        p.motionVectorScale = {static_cast<float>(w), static_cast<float>(h)};
        p.depth = ffxApiGetResourceDX12(s.depth.Get(), FFX_API_RESOURCE_STATE_COMPUTE_READ);
        p.motionVectors = ffxApiGetResourceDX12(s.motion.Get(), FFX_API_RESOURCE_STATE_COMPUTE_READ);
        plugin_.dispatch(&plugin_.context, &p.header);
        HR(s.list->Close());
        ID3D12CommandList* lists[] = {s.list.Get()};
        queue_->ExecuteCommandLists(1, lists);
        HR(queue_->Signal(fence_.Get(), ++value_));
        s.usedAt = value_;
    }
    // Aquí no hay interfaz: es el mismo buffer.
    void copyHudless(InputSet& s, const DXGI_SWAP_CHAIN_DESC1& d) {
        constexpr auto kRead = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
        if (!s.hudless || s.hudless->GetDesc().Width != d.Width || s.hudless->GetDesc().Height != d.Height)
            s.hudless = inputTexture(d.Format, d.Width, d.Height);
        ComPtr<ID3D12Resource> screen;
        HR(swapchain_->GetBuffer(swapchain_->GetCurrentBackBufferIndex(), IID_PPV_ARGS(&screen)));
        const D3D12_RESOURCE_BARRIER in[] = {transition(screen.Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_SOURCE),
                                             transition(s.hudless.Get(), kRead, D3D12_RESOURCE_STATE_COPY_DEST)};
        s.list->ResourceBarrier(2, in);
        s.list->CopyResource(s.hudless.Get(), screen.Get());
        const D3D12_RESOURCE_BARRIER out[] = {transition(screen.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_PRESENT),
                                              transition(s.hudless.Get(), D3D12_RESOURCE_STATE_COPY_DEST, kRead)};
        s.list->ResourceBarrier(2, out);
    }
    // Profundidad y vectores de la barra, lo único que se mueve en la escena.
    void fillInputs(const InputSet& s, UINT frame, UINT screenWidth, UINT w, UINT h) {
        if (!inputHeap_) {
            const D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 2 * kInFlight, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
            HR(device_->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&inputHeap_)));
            const D3D12_DESCRIPTOR_HEAP_DESC dd{D3D12_DESCRIPTOR_HEAP_TYPE_DSV, kInFlight, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
            HR(device_->CreateDescriptorHeap(&dd, IID_PPV_ARGS(&depthHeap_)));
        }
        const LONG scale = static_cast<LONG>(screenWidth / w), x = bar_ / scale;
        const D3D12_RECT rect{x, 0, x + 40 / scale, static_cast<LONG>(h)};
        // De ahora hacia el frame anterior, en parte de la pantalla.
        const float speed = bar_ > shownBar_ ? static_cast<float>(shownBar_ - bar_) / static_cast<float>(screenWidth) : 0.0f;
        const UINT step = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        auto rtv = inputHeap_->GetCPUDescriptorHandleForHeapStart();
        rtv.ptr += SIZE_T{2} * frame * step;
        const auto fill = [&](ID3D12Resource* r, DXGI_FORMAT format, const float (&back)[4], const float (&bar)[4]) {
            D3D12_RENDER_TARGET_VIEW_DESC view{};
            view.Format = format;
            view.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
            device_->CreateRenderTargetView(r, &view, rtv);
            const auto in = transition(r, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
            s.list->ResourceBarrier(1, &in);
            s.list->ClearRenderTargetView(rtv, back, 0, nullptr);
            s.list->ClearRenderTargetView(rtv, bar, 1, &rect);
            const auto out = transition(r, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            s.list->ResourceBarrier(1, &out);
            rtv.ptr += step;
        };
        if (o_.corner) {
            fill(s.depth.Get(), DXGI_FORMAT_R16_FLOAT, {0.9f}, {0.5f});
            fill(s.motion.Get(), DXGI_FORMAT_R16G16_FLOAT, {}, {speed});
            return;
        }
        // Con stencil, como la de Requiem.
        D3D12_DEPTH_STENCIL_VIEW_DESC dv{};
        dv.Format = DXGI_FORMAT_D32_FLOAT_S8X24_UINT;
        dv.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
        auto dsv = depthHeap_->GetCPUDescriptorHandleForHeapStart();
        dsv.ptr += SIZE_T{frame} * device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
        device_->CreateDepthStencilView(s.depth.Get(), &dv, dsv);
        const auto in = transition(s.depth.Get(), D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE);
        s.list->ResourceBarrier(1, &in);
        s.list->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 0.9f, 0, 0, nullptr);
        s.list->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 0.5f, 0, 1, &rect);
        const auto out = transition(s.depth.Get(), D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        s.list->ResourceBarrier(1, &out);
        fill(s.motion.Get(), DXGI_FORMAT_R16G16_FLOAT, {}, {speed});
    }
    ComPtr<ID3D12Resource> inputTexture(DXGI_FORMAT format, UINT w, UINT h) {
        D3D12_RESOURCE_DESC d{};
        d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        d.Width = w;
        d.Height = h;
        d.DepthOrArraySize = d.MipLevels = 1;
        d.Format = format;
        d.SampleDesc.Count = 1;
        d.Flags = format == DXGI_FORMAT_R32G8X24_TYPELESS ? D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL : D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_DEFAULT;
        ComPtr<ID3D12Resource> r;
        HR(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&r)));
        return r;
    }

    // Desde aquí cuenta la latencia: es cuando un juego lee el ratón.
    void beginFrame() {
        simulate(++frameId_);
        reflex_.mark(RENDERSUBMIT_START, frameId_);
    }
    void simulate(UINT64 id) {
        reflex_.mark(SIMULATION_START, id);
        const auto start = Clock::now();
        if (!o_.latencyFile.empty()) {
            LARGE_INTEGER now;
            QueryPerformanceCounter(&now);
            started_.push_back(now.QuadPart);
        }
        while (Clock::now() - start < std::chrono::duration<double, std::milli>(o_.cpuMs)) YieldProcessor();
        reflex_.mark(SIMULATION_END, id);
    }
    // Con --tuberia la lógica va en su hilo, un frame adelante del que dibuja, como en muchos juegos.
    void takeSimulated() {
        if (!simulation_.joinable()) {
            simulation_ = std::jthread([this](std::stop_token stop) {
                for (UINT64 id = 1; !stop.stop_requested(); ++id) {
                    reflex_.sleep();
                    simulate(id);
                    std::unique_lock lock(handoff_);
                    changed_.wait(lock, stop, [&] { return simulated_ == 0; });
                    simulated_ = id;
                    changed_.notify_all();
                }
            });
        }
        {
            std::unique_lock lock(handoff_);
            changed_.wait(lock, [&] { return simulated_ != 0; });
            frameId_ = std::exchange(simulated_, 0);
            changed_.notify_all();
        }
        const auto start = Clock::now();
        reflex_.mark(RENDERSUBMIT_START, frameId_);
        while (Clock::now() - start < std::chrono::duration<double, std::milli>(o_.cpuMs)) YieldProcessor();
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
    // Con --vaiven la carga brinca cada 2 s entre los dos valores, como al entrar y salir de una escena pesada; con --temblor cambia al azar en cada frame.
    UINT loadNow() {
        double load = copies_;
        if (o_.otherGpuMs > 0.0 && static_cast<long long>(std::chrono::duration<double>(Clock::now().time_since_epoch()).count() / 2.0) % 2) load *= o_.otherGpuMs / o_.gpuMs;
        if (o_.jitter > 0.0) load *= 1.0 + o_.jitter / 100.0 * (std::rand() * 2.0 / RAND_MAX - 1.0);
        return std::max(1u, static_cast<UINT>(load));
    }
    // Trabajo para la GPU del juego: copias entre dos texturas suyas, tantas como quepan en gpuMs.
    void prepareLoad() {
        for (auto& texture : load_) {
            D3D12_RESOURCE_DESC d{};
            d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
            d.Width = 3440;
            d.Height = 1440;
            d.DepthOrArraySize = d.MipLevels = 1;
            d.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
            d.SampleDesc.Count = 1;
            D3D12_HEAP_PROPERTIES heap{};
            heap.Type = D3D12_HEAP_TYPE_DEFAULT;
            const bool from = &texture == &load_[0];
            if (o_.shaderLoad && !from) d.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
            const auto copying = from ? D3D12_RESOURCE_STATE_COPY_SOURCE : D3D12_RESOURCE_STATE_COPY_DEST;
            const auto computing = from ? D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE : D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
            HR(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, o_.shaderLoad ? computing : copying,
                                                nullptr, IID_PPV_ARGS(&texture)));
        }
        shaderLoad_.pieces = o_.pieces;
        if (o_.shaderLoad) shaderLoad_.create(device_.Get(), load_[0].Get(), load_[1].Get());
        const UINT tries = o_.shaderLoad ? 10 * o_.pieces : 200;
        double perCopy = 0;
        for (int round = 0; round < 20; ++round) {  // las primeras suben el reloj de la GPU
            HR(allocators_[0]->Reset());
            HR(list_->Reset(allocators_[0].Get(), nullptr));
            addLoad(tries);
            HR(list_->Close());
            ID3D12CommandList* lists[] = {list_.Get()};
            const auto start = Clock::now();
            queue_->ExecuteCommandLists(1, lists);
            idle();
            perCopy = std::chrono::duration<double, std::milli>(Clock::now() - start).count() / tries;
        }
        copies_ = o_.passes ? o_.passes : static_cast<UINT>(o_.gpuMs / perCopy);
        std::printf("carga de %.1f ms: %u pasadas de %.3f ms\n", o_.gpuMs, copies_, perCopy);
    }

    void addLoad(UINT times) {
        if (o_.shaderLoad) return shaderLoad_.record(list_.Get(), times);
        for (UINT i = 0; i < times; ++i) list_->CopyResource(load_[1].Get(), load_[0].Get());
    }

    void draw(double t) {
        ComPtr<ID3D12Resource> target;
        if (o_.thread && swapchain_->GetCurrentBackBufferIndex() != expected_) throw std::runtime_error("el índice de buffer no avanzó con Present");
        HR(swapchain_->GetBuffer(swapchain_->GetCurrentBackBufferIndex(), IID_PPV_ARGS(&target)));
        const auto desc = target->GetDesc();
        // Como muchos juegos: dibuja con una vista sRGB sobre un buffer que no lo es.
        D3D12_RENDER_TARGET_VIEW_DESC view{};
        view.Format = o_.tenBits ? desc.Format : DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        view.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
        const auto rtv = heap_->GetCPUDescriptorHandleForHeapStart();
        // Y como otros: formato "el del buffer", que una swapchain normal admite.
        D3D12_RENDER_TARGET_VIEW_DESC same = view;
        same.Format = DXGI_FORMAT_UNKNOWN;
        device_->CreateRenderTargetView(target.Get(), &same, rtv);
        device_->CreateRenderTargetView(target.Get(), &view, rtv);

        const UINT slot = drawn_++ % kInFlight;
        if (usedAt_[slot]) HR(fence_->SetEventOnCompletion(usedAt_[slot], nullptr));
        HR(allocators_[slot]->Reset());
        HR(list_->Reset(allocators_[slot].Get(), nullptr));
        const auto in = transition(target.Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
        list_->ResourceBarrier(1, &in);
        const float back[] = {0.05f, 0.05f, 0.2f, 1.0f}, bar[] = {1.0f, 0.5f, 0.0f, 1.0f};
        list_->ClearRenderTargetView(rtv, back, 0, nullptr);
        const LONG w = static_cast<LONG>(desc.Width), x = static_cast<LONG>(t * 480.0) % (w - 40);
        bar_ = x;
        const D3D12_RECT rect{x, 0, x + 40, static_cast<LONG>(desc.Height)};
        list_->ClearRenderTargetView(rtv, bar, 1, &rect);
        if (!o_.latencyFile.empty()) {
            const float black[] = {0, 0, 0, 1}, white[] = {1, 1, 1, 1};
            const D3D12_RECT area = FrameCode::area();
            const auto cells = FrameCode::white(static_cast<unsigned>(frameId_ % FrameCode::kCount));
            list_->ClearRenderTargetView(rtv, black, 1, &area);
            list_->ClearRenderTargetView(rtv, white, static_cast<UINT>(cells.size()), cells.data());
        }
        if (copies_) addLoad(loadNow());
        const auto out = transition(target.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
        list_->ResourceBarrier(1, &out);
        HR(list_->Close());
        ID3D12CommandList* lists[] = {list_.Get()};
        queue_->ExecuteCommandLists(1, lists);
        HR(queue_->Signal(fence_.Get(), ++value_));
        usedAt_[slot] = value_;
    }

    const Options o_;
    UINT width_ = 1280, height_ = 720;
    int x_ = 200, y_ = 200;
    bool full_ = false;
    double worst_ = 0.0;
    UINT expected_ = 0;  // buffer que toca según la cuenta del juego
    const HANDLE timer_ = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    std::atomic<UINT64> wantedSize_ = 0;
    Plugin plugin_;
    FakeMenu menu_;
    FakeOverlay overlay_;
    RealStreamline streamline_;
    HWND window_ = nullptr;
    HANDLE waitable_ = nullptr;
    ComPtr<IDXGIFactory4> factory_;
    ComPtr<ID3D12Device> device_, other_;
    ComPtr<ID3D12CommandQueue> queue_;
    ComPtr<ID3D12Fence> fence_;
    ComPtr<ID3D12CommandAllocator> allocators_[kInFlight];
    ComPtr<ID3D12GraphicsCommandList> list_;
    ComPtr<ID3D12DescriptorHeap> heap_;
    ComPtr<IDXGISwapChain3> swapchain_;
    UINT64 value_ = 0, usedAt_[kInFlight] = {};
    UINT drawn_ = 0, inputFrame_ = 0;
    InputSet inputSets_[kInFlight];
    ComPtr<ID3D12DescriptorHeap> inputHeap_, depthHeap_;
    LONG bar_ = 0, shownBar_ = 0;  // dónde está la barra ahora y en el frame anterior
    UINT timeouts_ = 0, releases_ = 0;
    ReflexGame reflex_;
    UINT64 frameId_ = 0;
    std::mutex handoff_;
    std::condition_variable_any changed_;
    UINT64 simulated_ = 0;
    std::jthread simulation_;
    std::vector<LONGLONG> started_;
    ComPtr<ID3D12Resource> load_[2];
    UINT copies_ = 0;
    ShaderLoad shaderLoad_;
};

}  // namespace

int wmain(int argc, wchar_t** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::wstring a = argv[i];
        if (a == L"--debug") o.debug = true;
        else if (a == L"--amd") o.vendor = 0x1002;  // el juego en la AMD: con el monitor ahí, es el caso de la GPU del juego con monitor
        else if (a == L"--vsync") o.vsync = true;
        else if (a == L"--waitable") o.waitable = true;
        else if (a == L"--ciclos") o.cycles = true;
        else if (a == L"--grande") o.big = true;
        else if (a == L"--pantalla") o.fullscreen = true;
        else if (a == L"--10bits") o.tenBits = true;
        else if (a == L"--hilo") o.thread = true;
        else if (a == L"--sonda") o.probe = true;
        else if (a == L"--overlay") o.overlay = true;
        else if (a == L"--streamline" && i + 1 < argc) o.streamline = argv[++i];
        else if (a == L"--datos") o.inputs = true;
        else if (a == L"--fijo") o.inputs = o.fixedInputs = true;  // --datos sin cambiarles el tamaño
        else if (a == L"--hudless") o.inputs = o.hudless = true;
        else if (a == L"--esquina") o.inputs = o.corner = true;  // como FFXVI: datos en la esquina de texturas de toda la pantalla
        else if (a == L"--menu") o.menu = true;
        else if (a == L"--reflex") o.reflex = true;
        else if (a == L"--boost") o.reflex = o.boost = true;
        else if (a == L"--latencia" && i + 1 < argc) o.latencyFile = argv[++i];
        else if (a == L"--carga" && i + 1 < argc) o.gpuMs = std::wcstod(argv[++i], nullptr);
        else if (a == L"--shader") o.shaderLoad = true;
        else if (a == L"--pedazos" && i + 1 < argc) o.pieces = std::clamp<UINT>(static_cast<UINT>(std::wcstoul(argv[++i], nullptr, 10)), 1, 180);
        else if (a == L"--pasadas" && i + 1 < argc) o.passes = static_cast<UINT>(std::wcstoul(argv[++i], nullptr, 10));  // en vez de calcularlas: para comparar fps
        else if (a == L"--cpu" && i + 1 < argc) o.cpuMs = std::wcstod(argv[++i], nullptr);
        else if (a == L"--vaiven" && i + 1 < argc) o.otherGpuMs = std::wcstod(argv[++i], nullptr);
        else if (a == L"--temblor" && i + 1 < argc) o.jitter = std::wcstod(argv[++i], nullptr);
        else if (a == L"--tuberia") o.pipelined = true;
        else if (a == L"--nativo") o.nativeInputs = true;
        else if (a == L"--varia") o.varies = true;
        else if (a == L"--olas") o.varies = o.drifts = true;  // los fps suben y bajan despacio, 25 % cada 4 s
        else if (a == L"--antes") o.limitBefore = true;
        else if (a == L"--salida" && i + 1 < argc) o.outputFps = std::wcstod(argv[++i], nullptr);
        else if (a == L"--multi" && i + 1 < argc) o.multiplier = static_cast<unsigned>(std::wcstoul(argv[++i], nullptr, 10));
        else if (a == L"--adelanta") o.lowLatency = true;
        else if (a == L"--red" && i + 1 < argc) o.network = _wtoi(argv[++i]);
        else if (a == L"--experimental") o.experimental = true;
        else if (a == L"--generador" && i + 1 < argc) o.generator = _wtoi(argv[++i]);
        else if (a == L"--limite") o.menu = o.limitTest = true;
        else if (a == L"--prueba-velocidad") o.menu = o.speedTest = true;
        else if (a == L"--por-optiscaler") o.viaOptiScaler = true;
        else if (a == L"--fg-del-juego") o.viaOptiScaler = o.gameFg = true;
        else if (a == L"--plugin" && i + 1 < argc) o.plugin = argv[++i];
        else if (a == L"--dll" && i + 1 < argc) {
            const std::wstring path = argv[++i];
            const HMODULE dll = LoadLibraryW(path.c_str());
            std::printf("%ls: %s\n", path.c_str(), dll ? "cargada" : "NO se pudo cargar");
        }
        else if (a == L"--fps" && i + 1 < argc) o.fps = std::wcstod(argv[++i], nullptr);
        else if (a == L"--seconds" && i + 1 < argc) o.seconds = std::wcstod(argv[++i], nullptr);
        else {
            std::printf("opción desconocida: %ls\n", a.c_str());
            return 2;
        }
    }
    if (o.inputs && o.plugin.empty()) {
        std::printf("--datos necesita --plugin\n");
        return 2;
    }
    try {
        return Game(o).run();
    } catch (const std::exception& e) {
        std::printf("ERROR: %s\n", e.what());
        return 1;
    }
}
