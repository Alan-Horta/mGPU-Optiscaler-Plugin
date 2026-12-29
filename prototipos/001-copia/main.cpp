// Prototipo 001: la GPU "render" dibuja, copia a memoria compartida entre
// adaptadores, y la GPU "present" copia a su memoria local y presenta.
//
// Dueño de cada slot del ring (el estado se protege con App::ringMutex):
//   Free    -> nadie.
//   Filling -> hilo productor, grabando y enviando comandos.
//   Pending -> GPU render hasta que renderFence >= seq; desde ahí está listo y
//              la CPU puede entregarlo al presentador o descartarlo.
//   Reading -> GPU present hasta que releaseFence >= releaseValue.
// Un slot en Reading, o en Pending sin terminar, nunca se reutiliza.

#include <windows.h>

#include <d3d12.h>
#include <dxgi1_6.h>
#include <dxgidebug.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace {

constexpr UINT kWidth = 3440;
constexpr UINT kHeight = 1440;
constexpr UINT kRing = 3;
constexpr DXGI_FORMAT kFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
constexpr double kBarSpeed = 960.0;  // px/s: entero por frame a 60 y a 80 fps
constexpr LONG kBarWidth = 40;
constexpr double kNoData = -1.0;

// ---------------------------------------------------------------- utilidades

void check(HRESULT hr, const char* what) {
    if (FAILED(hr)) {
        char text[256];
        std::snprintf(text, sizeof(text), "%s: HRESULT 0x%08lX", what, static_cast<unsigned long>(hr));
        throw std::runtime_error(text);
    }
}
#define HR(expr) check((expr), #expr)

int64_t qpcNow() {
    LARGE_INTEGER v;
    QueryPerformanceCounter(&v);
    return v.QuadPart;
}

int64_t qpcFrequency() {
    static const int64_t frequency = [] {
        LARGE_INTEGER v;
        QueryPerformanceFrequency(&v);
        return v.QuadPart;
    }();
    return frequency;
}

double ticksToMs(int64_t ticks) {
    return 1000.0 * static_cast<double>(ticks) / static_cast<double>(qpcFrequency());
}

HANDLE makeEvent(bool manualReset) {
    HANDLE h = CreateEventW(nullptr, manualReset, FALSE, nullptr);
    if (!h) throw std::runtime_error("CreateEvent falló");
    return h;
}

// ---------------------------------------------------------------- argumentos

struct Options {
    std::wstring render = L"3080";
    std::wstring present = L"6600";
    double fps = 60.0;
    double seconds = 0.0;  // 0 = hasta cerrar la ventana
    bool vsync = true;
    bool debug = false;
    bool list = false;
    std::wstring csv = L"frames.csv";
};

void printUsage() {
    std::puts(
        "copia001 [opciones]\n"
        "  --list             lista adaptadores y sale\n"
        "  --render <x>       adaptador que dibuja: índice o parte del nombre (3080)\n"
        "  --present <x>      adaptador que presenta: índice o parte del nombre (6600)\n"
        "  --fps <n>          ritmo base (60)\n"
        "  --vsync <0|1>      1 = VSync (por defecto); 0 = tearing permitido, para VRR\n"
        "  --seconds <n>      duración; 0 = hasta Esc o cerrar (0)\n"
        "  --csv <ruta>       salida por frame (frames.csv)\n"
        "  --debug            capa de depuración de D3D12");
}

double parseNumber(const std::wstring& text) {
    wchar_t* end = nullptr;
    const double value = std::wcstod(text.c_str(), &end);
    if (text.empty() || *end != L'\0') throw std::runtime_error("argumento numérico inválido");
    return value;
}

Options parseOptions(int argc, wchar_t** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::wstring a = argv[i];
        auto next = [&]() -> std::wstring {
            if (i + 1 >= argc) throw std::runtime_error("falta el valor de un argumento");
            return argv[++i];
        };
        if (a == L"--render") o.render = next();
        else if (a == L"--present") o.present = next();
        else if (a == L"--fps") o.fps = parseNumber(next());
        else if (a == L"--seconds") o.seconds = parseNumber(next());
        else if (a == L"--vsync") o.vsync = parseNumber(next()) != 0.0;
        else if (a == L"--csv") o.csv = next();
        else if (a == L"--debug") o.debug = true;
        else if (a == L"--list") o.list = true;
        else {
            printUsage();
            throw std::runtime_error("argumento desconocido");
        }
    }
    if (!(o.fps >= 1.0 && o.fps <= 1000.0)) throw std::runtime_error("--fps debe estar entre 1 y 1000");
    if (!(o.seconds >= 0.0 && o.seconds <= 86400.0)) throw std::runtime_error("--seconds fuera de rango");
    return o;
}

// --------------------------------------------------------------- adaptadores

struct Adapter {
    ComPtr<IDXGIAdapter1> adapter;
    DXGI_ADAPTER_DESC1 desc{};
    std::vector<DXGI_OUTPUT_DESC> outputs;
};

std::vector<Adapter> listAdapters(IDXGIFactory6* factory) {
    std::vector<Adapter> result;
    ComPtr<IDXGIAdapter1> adapter;
    for (UINT i = 0; factory->EnumAdapters1(i, adapter.ReleaseAndGetAddressOf()) == S_OK; ++i) {
        Adapter a;
        HR(adapter->GetDesc1(&a.desc));
        if (a.desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;
        a.adapter = adapter;
        ComPtr<IDXGIOutput> output;
        for (UINT j = 0; adapter->EnumOutputs(j, output.ReleaseAndGetAddressOf()) == S_OK; ++j) {
            DXGI_OUTPUT_DESC od{};
            HR(output->GetDesc(&od));
            a.outputs.push_back(od);
        }
        result.push_back(std::move(a));
    }
    return result;
}

DWORD outputHz(const DXGI_OUTPUT_DESC& output) {
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    return EnumDisplaySettingsW(output.DeviceName, ENUM_CURRENT_SETTINGS, &mode) ? mode.dmDisplayFrequency : 0;
}

void printAdapter(const char* role, size_t index, const Adapter& a) {
    std::printf("%s [%zu] %ls\n", role, index, a.desc.Description);
    if (a.outputs.empty()) std::puts("    sin salidas conectadas");
    for (const auto& o : a.outputs) {
        const RECT& r = o.DesktopCoordinates;
        std::printf("    %ls  %ldx%ld en (%ld,%ld), %lu Hz\n", o.DeviceName, r.right - r.left, r.bottom - r.top,
                    r.left, r.top, outputHz(o));
    }
}

size_t findAdapter(const std::vector<Adapter>& adapters, const std::wstring& key) {
    // Un número corto es un índice; "3080" o "6600" se buscan en el nombre.
    if (key.size() == 1 && key[0] >= L'0' && key[0] <= L'9') {
        const size_t index = static_cast<size_t>(key[0] - L'0');
        if (index < adapters.size()) return index;
        throw std::runtime_error("índice de adaptador inexistente");
    }
    for (size_t i = 0; i < adapters.size(); ++i) {
        if (std::wcsstr(adapters[i].desc.Description, key.c_str())) return i;
    }
    throw std::runtime_error("no se encontró un adaptador pedido; usa --list");
}

// ------------------------------------------------------------- GPU y mensajes

struct Gpu {
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> direct;
    ComPtr<ID3D12CommandQueue> copy;
    ComPtr<ID3D12InfoQueue> info;
    UINT64 nextMessage = 0;
};

ComPtr<ID3D12CommandQueue> makeQueue(ID3D12Device* device, D3D12_COMMAND_LIST_TYPE type) {
    D3D12_COMMAND_QUEUE_DESC desc{};
    desc.Type = type;
    desc.Priority = D3D12_COMMAND_QUEUE_PRIORITY_HIGH;
    ComPtr<ID3D12CommandQueue> queue;
    HR(device->CreateCommandQueue(&desc, IID_PPV_ARGS(&queue)));
    return queue;
}

Gpu makeGpu(IDXGIAdapter1* adapter, bool debug) {
    Gpu g;
    HR(D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&g.device)));
    g.direct = makeQueue(g.device.Get(), D3D12_COMMAND_LIST_TYPE_DIRECT);
    g.copy = makeQueue(g.device.Get(), D3D12_COMMAND_LIST_TYPE_COPY);
    if (debug) {
        HR(g.device.As(&g.info));
        HR(g.info->SetMessageCountLimit(~0ull));
        // Aviso de rendimiento esperado: el patrón se dibuja con clears de varios colores.
        D3D12_MESSAGE_ID deny[] = {D3D12_MESSAGE_ID_CLEARRENDERTARGETVIEW_MISMATCHINGCLEARVALUE};
        D3D12_INFO_QUEUE_FILTER filter{};
        filter.DenyList.NumIDs = 1;
        filter.DenyList.pIDList = deny;
        HR(g.info->PushStorageFilter(&filter));
    }
    return g;
}

struct DebugCounts {
    uint64_t errors = 0;
    uint64_t warnings = 0;
};

void drainD3D12(Gpu& gpu, const char* name, DebugCounts& counts) {
    if (!gpu.info) return;
    for (const UINT64 total = gpu.info->GetNumStoredMessages(); gpu.nextMessage < total; ++gpu.nextMessage) {
        SIZE_T size = 0;
        if (FAILED(gpu.info->GetMessage(gpu.nextMessage, nullptr, &size))) continue;
        std::vector<std::byte> bytes(size);
        auto* m = reinterpret_cast<D3D12_MESSAGE*>(bytes.data());
        if (FAILED(gpu.info->GetMessage(gpu.nextMessage, m, &size))) continue;
        const bool error =
            m->Severity == D3D12_MESSAGE_SEVERITY_ERROR || m->Severity == D3D12_MESSAGE_SEVERITY_CORRUPTION;
        const bool warning = m->Severity == D3D12_MESSAGE_SEVERITY_WARNING;
        if (!error && !warning) continue;
        uint64_t& count = error ? counts.errors : counts.warnings;
        if (++count <= 20) std::printf("[D3D12 %s %s] %s\n", name, error ? "ERROR" : "aviso", m->pDescription);
    }
}

void drainDxgi(IDXGIInfoQueue* info, UINT64& next, DebugCounts& counts) {
    if (!info) return;
    for (const UINT64 total = info->GetNumStoredMessages(DXGI_DEBUG_DXGI); next < total; ++next) {
        SIZE_T size = 0;
        if (FAILED(info->GetMessage(DXGI_DEBUG_DXGI, next, nullptr, &size))) continue;
        std::vector<std::byte> bytes(size);
        auto* m = reinterpret_cast<DXGI_INFO_QUEUE_MESSAGE*>(bytes.data());
        if (FAILED(info->GetMessage(DXGI_DEBUG_DXGI, next, m, &size))) continue;
        const bool error = m->Severity == DXGI_INFO_QUEUE_MESSAGE_SEVERITY_ERROR ||
                           m->Severity == DXGI_INFO_QUEUE_MESSAGE_SEVERITY_CORRUPTION;
        const bool warning = m->Severity == DXGI_INFO_QUEUE_MESSAGE_SEVERITY_WARNING;
        if (!error && !warning) continue;
        uint64_t& count = error ? counts.errors : counts.warnings;
        if (++count <= 20) std::printf("[DXGI %s] %s\n", error ? "ERROR" : "aviso", m->pDescription);
    }
}

// ------------------------------------------------------- recursos y comandos

D3D12_RESOURCE_DESC textureDesc(D3D12_RESOURCE_FLAGS flags, D3D12_TEXTURE_LAYOUT layout) {
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width = kWidth;
    d.Height = kHeight;
    d.DepthOrArraySize = 1;
    d.MipLevels = 1;
    d.Format = kFormat;
    d.SampleDesc.Count = 1;
    d.Layout = layout;
    d.Flags = flags;
    return d;
}

ComPtr<ID3D12Resource> makeLocalTexture(ID3D12Device* device, D3D12_RESOURCE_FLAGS flags) {
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    const auto desc = textureDesc(flags, D3D12_TEXTURE_LAYOUT_UNKNOWN);
    ComPtr<ID3D12Resource> r;
    HR(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COMMON, nullptr,
                                       IID_PPV_ARGS(&r)));
    return r;
}

D3D12_RESOURCE_BARRIER transition(ID3D12Resource* r, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = r;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = before;
    b.Transition.StateAfter = after;
    return b;
}

struct Commands {
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;

    void create(ID3D12Device* device, D3D12_COMMAND_LIST_TYPE type) {
        HR(device->CreateCommandAllocator(type, IID_PPV_ARGS(&allocator)));
        HR(device->CreateCommandList(0, type, allocator.Get(), nullptr, IID_PPV_ARGS(&list)));
        HR(list->Close());
    }
    // Quien llama garantiza que la GPU terminó con el uso anterior.
    void begin() {
        HR(allocator->Reset());
        HR(list->Reset(allocator.Get(), nullptr));
    }
    void submit(ID3D12CommandQueue* queue) {
        HR(list->Close());
        ID3D12CommandList* lists[] = {list.Get()};
        queue->ExecuteCommandLists(1, lists);
    }
};

// Dos timestamps por entrada en una cola COPY.
class CopyTimer {
public:
    void create(const Gpu& gpu) {
        D3D12_FEATURE_DATA_D3D12_OPTIONS3 options{};
        HR(gpu.device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS3, &options, sizeof(options)));
        if (!options.CopyQueueTimestampQueriesSupported) return;
        HR(gpu.copy->GetTimestampFrequency(&frequency_));
        D3D12_QUERY_HEAP_DESC qd{};
        qd.Type = D3D12_QUERY_HEAP_TYPE_COPY_QUEUE_TIMESTAMP;
        qd.Count = kRing * 2;
        HR(gpu.device->CreateQueryHeap(&qd, IID_PPV_ARGS(&heap_)));
        D3D12_HEAP_PROPERTIES hp{};
        hp.Type = D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC rd{};
        rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        rd.Width = kRing * 2 * sizeof(UINT64);
        rd.Height = 1;
        rd.DepthOrArraySize = 1;
        rd.MipLevels = 1;
        rd.SampleDesc.Count = 1;
        rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        HR(gpu.device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                               IID_PPV_ARGS(&readback_)));
        void* p = nullptr;
        HR(readback_->Map(0, nullptr, &p));
        data_ = static_cast<const UINT64*>(p);
    }
    bool supported() const { return data_ != nullptr; }
    void start(ID3D12GraphicsCommandList* list, UINT i) {
        if (data_) list->EndQuery(heap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, i * 2);
    }
    void stop(ID3D12GraphicsCommandList* list, UINT i) {
        if (!data_) return;
        list->EndQuery(heap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, i * 2 + 1);
        list->ResolveQueryData(heap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, i * 2, 2, readback_.Get(),
                               i * 2 * sizeof(UINT64));
    }
    // Solo cuando el fence de esa copia ya señaló.
    double readMs(UINT i) const {
        if (!data_ || data_[i * 2 + 1] < data_[i * 2]) return kNoData;
        return 1000.0 * static_cast<double>(data_[i * 2 + 1] - data_[i * 2]) / static_cast<double>(frequency_);
    }

private:
    ComPtr<ID3D12QueryHeap> heap_;
    ComPtr<ID3D12Resource> readback_;
    const UINT64* data_ = nullptr;
    UINT64 frequency_ = 1;
};

// -------------------------------------------------------------------- patrón

void addDigit(std::vector<D3D12_RECT>& rects, int digit, LONG x, LONG y) {
    constexpr LONG w = 80, h = 160, t = 16;
    // Bits: arriba, sup. izq., sup. der., medio, inf. izq., inf. der., abajo
    constexpr std::array<unsigned, 10> kSegments = {0b1110111, 0b0100100, 0b1011101, 0b1101101, 0b0101110,
                                                    0b1101011, 0b1111011, 0b0100101, 0b1111111, 0b1101111};
    const std::array<D3D12_RECT, 7> r = {{{x, y, x + w, y + t},
                                          {x, y, x + t, y + h / 2},
                                          {x + w - t, y, x + w, y + h / 2},
                                          {x, y + h / 2 - t / 2, x + w, y + h / 2 + t / 2},
                                          {x, y + h / 2, x + t, y + h},
                                          {x + w - t, y + h / 2, x + w, y + h},
                                          {x, y + h - t, x + w, y + h}}};
    for (size_t i = 0; i < r.size(); ++i) {
        if (kSegments[static_cast<size_t>(digit)] & (1u << i)) rects.push_back(r[i]);
    }
}

// --------------------------------------------------------------------- app

enum class FrameStatus : uint8_t { NotPresented, Presented, Dropped, Skipped };

struct FrameRecord {
    FrameStatus status = FrameStatus::NotPresented;
    double renderCopyMs = kNoData;
    double presentCopyMs = kNoData;
    double presentAtMs = kNoData;
    double intervalMs = kNoData;
};

enum class SlotState { Free, Filling, Pending, Reading };

struct Slot {
    SlotState state = SlotState::Free;
    UINT64 seq = 0;           // valor de renderFence que lo completa
    UINT64 releaseValue = 0;  // valor de releaseFence que lo libera
    size_t frame = 0;
};

class App {
public:
    explicit App(const Options& options) : options_(options) {
        stopEvent_ = makeEvent(true);
        frameReadyEvent_ = makeEvent(false);
        submittedEvent_ = makeEvent(false);
        localEvent_ = makeEvent(false);
    }
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    int run();

private:
    void createDevices();
    void createTransport();
    void createWindow();
    void createSwapchain();
    void createFrameResources();
    void drawPattern(ID3D12GraphicsCommandList* list, UINT slot, uint64_t frame);
    int acquireForRender();
    void produce();
    bool takeNewest(UINT& slot, UINT64& pendingSeq);
    void present();
    void harvestPresentCopy(UINT local);
    void waitIdle(ID3D12Device* device, ID3D12CommandQueue* queue);
    void requestStop() {
        stop_ = true;
        SetEvent(stopEvent_);
    }
    void drainMessages();
    void writeCsv() const;
    void printSummary() const;
    static LRESULT CALLBACK windowProc(HWND, UINT, WPARAM, LPARAM);

    template <class F>
    void guarded(const char* name, F&& body) {
        try {
            body();
        } catch (const std::exception& e) {
            std::printf("ERROR en %s: %s\n", name, e.what());
            for (const Gpu* g : {&render_, &present_}) {
                const HRESULT reason = g->device->GetDeviceRemovedReason();
                if (FAILED(reason)) std::printf("  dispositivo perdido: 0x%08lX\n", static_cast<unsigned long>(reason));
            }
            failed_ = true;
            requestStop();
        }
    }

    Options options_;
    ComPtr<IDXGIFactory6> factory_;
    ComPtr<IDXGIInfoQueue> dxgiInfo_;
    UINT64 dxgiNext_ = 0;
    DebugCounts debugCounts_;
    Gpu render_, present_;
    RECT windowRect_{0, 0, static_cast<LONG>(kWidth), static_cast<LONG>(kHeight)};
    HWND window_ = nullptr;

    // Transporte. Cada GPU tiene su propia vista del mismo heap y de los mismos fences.
    ComPtr<ID3D12Heap> heapOnRender_, heapOnPresent_;
    std::array<ComPtr<ID3D12Resource>, kRing> sharedOnRender_, sharedOnPresent_;
    ComPtr<ID3D12Fence> renderFenceOnRender_, renderFenceOnPresent_;    // señala la copia de la GPU render
    ComPtr<ID3D12Fence> releaseFenceOnRender_, releaseFenceOnPresent_;  // señala la copia de la GPU present

    // Lado render: un juego por slot; vive y se libera con el slot.
    std::array<ComPtr<ID3D12Resource>, kRing> targets_;
    ComPtr<ID3D12DescriptorHeap> rtvHeap_;
    UINT rtvStep_ = 0;
    std::array<Commands, kRing> drawCommands_, renderCopyCommands_;
    ComPtr<ID3D12Fence> drawFence_;
    CopyTimer renderTimer_;
    std::vector<D3D12_RECT> digitRects_;

    // Lado present: ring local aparte; localFence_ (cola DIRECT) indica cuándo reutilizar cada entrada.
    std::array<ComPtr<ID3D12Resource>, kRing> localTextures_;
    std::array<Commands, kRing> presentCopyCommands_, blitCommands_;
    ComPtr<ID3D12Fence> localFence_;
    std::array<UINT64, kRing> localValues_{};
    std::array<size_t, kRing> localFrames_{};
    CopyTimer presentTimer_;
    ComPtr<IDXGISwapChain3> swapchain_;
    std::array<ComPtr<ID3D12Resource>, kRing> backbuffers_;
    HANDLE latencyWaitable_ = nullptr;
    bool tearing_ = false;

    std::mutex ringMutex_;
    std::array<Slot, kRing> slots_;
    UINT64 releaseCounter_ = 0;  // solo el hilo presentador

    std::vector<FrameRecord> records_;  // tamaño fijo; cada entrada la escribe el dueño del frame
    std::atomic<size_t> frameCount_{0};
    std::atomic<uint64_t> presented_{0}, dropped_{0}, skipped_{0};
    int64_t startQpc_ = 0;
    FILE* csvFile_ = nullptr;

    std::atomic<bool> stop_{false}, failed_{false};
    HANDLE stopEvent_ = nullptr, frameReadyEvent_ = nullptr, submittedEvent_ = nullptr, localEvent_ = nullptr;
};

void App::createDevices() {
    if (options_.debug) {
        ComPtr<ID3D12Debug> debug;
        HR(D3D12GetDebugInterface(IID_PPV_ARGS(&debug)));
        debug->EnableDebugLayer();
        HR(DXGIGetDebugInterface1(0, IID_PPV_ARGS(&dxgiInfo_)));
        HR(dxgiInfo_->SetMessageCountLimit(DXGI_DEBUG_DXGI, ~0ull));
    }
    HR(CreateDXGIFactory2(options_.debug ? DXGI_CREATE_FACTORY_DEBUG : 0, IID_PPV_ARGS(&factory_)));
    const auto adapters = listAdapters(factory_.Get());
    const size_t r = findAdapter(adapters, options_.render);
    const size_t p = findAdapter(adapters, options_.present);
    if (r == p) throw std::runtime_error("--render y --present deben ser adaptadores distintos");
    printAdapter("RENDER ", r, adapters[r]);
    printAdapter("PRESENT", p, adapters[p]);
    if (adapters[p].outputs.empty()) {
        std::puts("AVISO: el monitor no está en la GPU que presenta; Windows hará otra copia y estos tiempos de "
                  "pantalla no valen como medición.");
    } else {
        windowRect_ = adapters[p].outputs[0].DesktopCoordinates;
    }
    const LONG w = windowRect_.right - windowRect_.left, h = windowRect_.bottom - windowRect_.top;
    if (w != static_cast<LONG>(kWidth) || h != static_cast<LONG>(kHeight)) {
        std::printf("AVISO: la salida es %ldx%ld; la imagen de %ux%u se escalará.\n", w, h, kWidth, kHeight);
    }
    render_ = makeGpu(adapters[r].adapter.Get(), options_.debug);
    present_ = makeGpu(adapters[p].adapter.Get(), options_.debug);
}

void App::createTransport() {
    for (const Gpu* g : {&render_, &present_}) {
        D3D12_FEATURE_DATA_D3D12_OPTIONS o{};
        HR(g->device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS, &o, sizeof(o)));
        std::printf("%s: CrossAdapterRowMajorTextureSupported=%d\n", g == &render_ ? "render" : "present",
                    o.CrossAdapterRowMajorTextureSupported);
    }

    const auto desc = textureDesc(D3D12_RESOURCE_FLAG_ALLOW_CROSS_ADAPTER, D3D12_TEXTURE_LAYOUT_ROW_MAJOR);
    const auto ri = render_.device->GetResourceAllocationInfo(0, 1, &desc);
    const auto pi = present_.device->GetResourceAllocationInfo(0, 1, &desc);
    if (ri.SizeInBytes == UINT64_MAX || pi.SizeInBytes == UINT64_MAX) {
        throw std::runtime_error("un driver rechaza la textura row-major entre adaptadores");
    }
    const UINT64 alignment = std::max(ri.Alignment, pi.Alignment);
    const UINT64 stride = (std::max(ri.SizeInBytes, pi.SizeInBytes) + alignment - 1) / alignment * alignment;
    std::printf("textura compartida: render %llu bytes (alin. %llu), present %llu bytes (alin. %llu)\n",
                ri.SizeInBytes, ri.Alignment, pi.SizeInBytes, pi.Alignment);

    D3D12_HEAP_DESC hd{};
    hd.SizeInBytes = stride * kRing;
    hd.Properties.Type = D3D12_HEAP_TYPE_DEFAULT;
    hd.Alignment = alignment;
    hd.Flags = D3D12_HEAP_FLAG_SHARED | D3D12_HEAP_FLAG_SHARED_CROSS_ADAPTER;
    HR(render_.device->CreateHeap(&hd, IID_PPV_ARGS(&heapOnRender_)));

    HANDLE handle = nullptr;
    HR(render_.device->CreateSharedHandle(heapOnRender_.Get(), nullptr, GENERIC_ALL, nullptr, &handle));
    HRESULT hr = present_.device->OpenSharedHandle(handle, IID_PPV_ARGS(&heapOnPresent_));
    CloseHandle(handle);
    check(hr, "present: OpenSharedHandle(heap)");

    for (UINT i = 0; i < kRing; ++i) {
        HR(render_.device->CreatePlacedResource(heapOnRender_.Get(), stride * i, &desc, D3D12_RESOURCE_STATE_COMMON,
                                                nullptr, IID_PPV_ARGS(&sharedOnRender_[i])));
        HR(present_.device->CreatePlacedResource(heapOnPresent_.Get(), stride * i, &desc, D3D12_RESOURCE_STATE_COMMON,
                                                 nullptr, IID_PPV_ARGS(&sharedOnPresent_[i])));
    }

    auto shareFence = [](Gpu& owner, Gpu& other, ComPtr<ID3D12Fence>& onOwner, ComPtr<ID3D12Fence>& onOther) {
        HR(owner.device->CreateFence(0, D3D12_FENCE_FLAG_SHARED | D3D12_FENCE_FLAG_SHARED_CROSS_ADAPTER,
                                     IID_PPV_ARGS(&onOwner)));
        HANDLE h = nullptr;
        HR(owner.device->CreateSharedHandle(onOwner.Get(), nullptr, GENERIC_ALL, nullptr, &h));
        const HRESULT result = other.device->OpenSharedHandle(h, IID_PPV_ARGS(&onOther));
        CloseHandle(h);
        check(result, "OpenSharedHandle(fence)");
    };
    shareFence(render_, present_, renderFenceOnRender_, renderFenceOnPresent_);
    shareFence(present_, render_, releaseFenceOnPresent_, releaseFenceOnRender_);
    std::puts("transporte entre adaptadores creado");
}

LRESULT CALLBACK App::windowProc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp) {
    if (message == WM_NCCREATE) {
        const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
    }
    auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    // Cerrar solo pide parar: la ventana debe sobrevivir a la swapchain.
    if (app && (message == WM_CLOSE || (message == WM_KEYDOWN && wp == VK_ESCAPE))) {
        app->requestStop();
        return 0;
    }
    if (message == WM_SETCURSOR) {
        SetCursor(nullptr);
        return TRUE;
    }
    return DefWindowProcW(hwnd, message, wp, lp);
}

void App::createWindow() {
    WNDCLASSW wc{};
    wc.lpfnWndProc = windowProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"copia001";
    if (!RegisterClassW(&wc)) throw std::runtime_error("RegisterClass falló");
    window_ = CreateWindowExW(0, wc.lpszClassName, L"copia001", WS_POPUP, windowRect_.left, windowRect_.top,
                              windowRect_.right - windowRect_.left, windowRect_.bottom - windowRect_.top, nullptr,
                              nullptr, wc.hInstance, this);
    if (!window_) throw std::runtime_error("CreateWindow falló");
}

void App::createSwapchain() {
    BOOL allowTearing = FALSE;
    if (FAILED(factory_->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allowTearing, sizeof(allowTearing)))) {
        allowTearing = FALSE;
    }
    tearing_ = allowTearing && !options_.vsync;

    DXGI_SWAP_CHAIN_DESC1 d{};
    d.Width = kWidth;
    d.Height = kHeight;
    d.Format = kFormat;
    d.SampleDesc.Count = 1;
    d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    d.BufferCount = kRing;
    d.Scaling = DXGI_SCALING_STRETCH;
    d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    d.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    if (tearing_) d.Flags |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
    ComPtr<IDXGISwapChain1> sc;
    HR(factory_->CreateSwapChainForHwnd(present_.direct.Get(), window_, &d, nullptr, nullptr, &sc));
    HR(factory_->MakeWindowAssociation(window_, DXGI_MWA_NO_ALT_ENTER));
    HR(sc.As(&swapchain_));
    HR(swapchain_->SetMaximumFrameLatency(1));
    latencyWaitable_ = swapchain_->GetFrameLatencyWaitableObject();
    if (!latencyWaitable_) throw std::runtime_error("la swapchain no dio objeto waitable");
    for (UINT i = 0; i < kRing; ++i) HR(swapchain_->GetBuffer(i, IID_PPV_ARGS(&backbuffers_[i])));
}

void App::createFrameResources() {
    ID3D12Device* rd = render_.device.Get();
    ID3D12Device* pd = present_.device.Get();
    D3D12_DESCRIPTOR_HEAP_DESC hd{};
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    hd.NumDescriptors = kRing;
    HR(rd->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&rtvHeap_)));
    rtvStep_ = rd->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    for (UINT i = 0; i < kRing; ++i) {
        targets_[i] = makeLocalTexture(rd, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = rtvHeap_->GetCPUDescriptorHandleForHeapStart();
        rtv.ptr += static_cast<SIZE_T>(i) * rtvStep_;
        rd->CreateRenderTargetView(targets_[i].Get(), nullptr, rtv);
        drawCommands_[i].create(rd, D3D12_COMMAND_LIST_TYPE_DIRECT);
        renderCopyCommands_[i].create(rd, D3D12_COMMAND_LIST_TYPE_COPY);

        localTextures_[i] = makeLocalTexture(pd, D3D12_RESOURCE_FLAG_NONE);
        presentCopyCommands_[i].create(pd, D3D12_COMMAND_LIST_TYPE_COPY);
        blitCommands_[i].create(pd, D3D12_COMMAND_LIST_TYPE_DIRECT);
    }
    HR(rd->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&drawFence_)));
    HR(pd->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&localFence_)));
    renderTimer_.create(render_);
    presentTimer_.create(present_);
    std::printf("timestamps en cola COPY: render=%d present=%d\n", renderTimer_.supported(), presentTimer_.supported());
    digitRects_.reserve(20 * 7);

    // Reservado antes de empezar: sin asignaciones por frame. Sin --seconds, hasta una hora.
    const double seconds = options_.seconds > 0.0 ? options_.seconds + 5.0 : 3600.0;
    records_.resize(static_cast<size_t>(seconds * options_.fps) + 1);
}

void App::drawPattern(ID3D12GraphicsCommandList* list, UINT slot, uint64_t frame) {
    D3D12_CPU_DESCRIPTOR_HANDLE rtv = rtvHeap_->GetCPUDescriptorHandleForHeapStart();
    rtv.ptr += static_cast<SIZE_T>(slot) * rtvStep_;
    auto toTarget = transition(targets_[slot].Get(), D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_RENDER_TARGET);
    list->ResourceBarrier(1, &toTarget);

    constexpr float background[] = {0.05f, 0.05f, 0.08f, 1.0f};
    constexpr float white[] = {1.0f, 1.0f, 1.0f, 1.0f};
    constexpr float yellow[] = {1.0f, 0.8f, 0.1f, 1.0f};
    list->ClearRenderTargetView(rtv, background, 0, nullptr);

    // La posición sale del número de frame: un descarte se ve como un salto.
    const auto travelled = static_cast<uint64_t>(static_cast<double>(frame) * kBarSpeed / options_.fps + 0.5);
    const LONG x = static_cast<LONG>(travelled % kWidth);
    const LONG right = x + kBarWidth;
    const D3D12_RECT bar[2] = {{x, 0, std::min(right, static_cast<LONG>(kWidth)), static_cast<LONG>(kHeight)},
                               {0, 0, right - static_cast<LONG>(kWidth), static_cast<LONG>(kHeight)}};
    list->ClearRenderTargetView(rtv, white, right > static_cast<LONG>(kWidth) ? 2 : 1, bar);

    digitRects_.clear();
    uint64_t rest = frame;
    LONG digitX = 900;
    do {
        addDigit(digitRects_, static_cast<int>(rest % 10), digitX, 80);
        rest /= 10;
        digitX -= 110;
    } while (rest && digitX > 0);
    list->ClearRenderTargetView(rtv, yellow, static_cast<UINT>(digitRects_.size()), digitRects_.data());

    auto toCommon = transition(targets_[slot].Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COMMON);
    list->ResourceBarrier(1, &toCommon);
}

// Devuelve un slot en Filling, o -1 si las GPUs están usando los tres.
int App::acquireForRender() {
    std::lock_guard lock(ringMutex_);
    const UINT64 released = releaseFenceOnRender_->GetCompletedValue();
    const UINT64 rendered = renderFenceOnRender_->GetCompletedValue();
    // UINT64_MAX significa dispositivo perdido, no trabajo terminado.
    if (released == UINT64_MAX || rendered == UINT64_MAX) throw std::runtime_error("fence compartido perdido");

    int chosen = -1;
    for (UINT i = 0; i < kRing; ++i) {
        Slot& s = slots_[i];
        if (s.state == SlotState::Reading && released >= s.releaseValue) s.state = SlotState::Free;
        if (s.state == SlotState::Free && chosen < 0) chosen = static_cast<int>(i);
    }
    if (chosen < 0) {
        // Sin slot libre: se descarta el listo más viejo.
        for (UINT i = 0; i < kRing; ++i) {
            const Slot& s = slots_[i];
            if (s.state != SlotState::Pending || s.seq > rendered) continue;
            if (chosen < 0 || s.seq < slots_[static_cast<UINT>(chosen)].seq) chosen = static_cast<int>(i);
        }
        if (chosen < 0) return -1;
        FrameRecord& r = records_[slots_[static_cast<UINT>(chosen)].frame];
        r.status = FrameStatus::Dropped;
        r.renderCopyMs = renderTimer_.readMs(static_cast<UINT>(chosen));
        ++dropped_;
    }
    slots_[static_cast<UINT>(chosen)].state = SlotState::Filling;
    return chosen;
}

void App::produce() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    const HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!timer) throw std::runtime_error("CreateWaitableTimerEx falló");
    const double period = static_cast<double>(qpcFrequency()) / options_.fps;
    const int64_t spin = qpcFrequency() / 1000;  // el último ms se espera activamente
    UINT64 seq = 0;

    for (size_t frame = 0; !stop_; ++frame) {
        if (frame >= records_.size()) {
            std::puts("registro lleno: se termina la corrida");
            requestStop();
            break;
        }
        const int64_t deadline = startQpc_ + static_cast<int64_t>(static_cast<double>(frame) * period);
        const int64_t remaining = deadline - qpcNow();
        if (remaining > spin) {
            LARGE_INTEGER due;
            due.QuadPart = -((remaining - spin) * 10'000'000 / qpcFrequency());
            SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE);
            const HANDLE handles[] = {stopEvent_, timer};
            if (WaitForMultipleObjects(2, handles, FALSE, INFINITE) == WAIT_OBJECT_0) break;
        }
        while (qpcNow() < deadline) YieldProcessor();

        // Más de un periodo tarde: se salta el frame en vez de acumular atraso.
        const bool late = static_cast<double>(qpcNow() - deadline) > period;
        const int acquired = late ? -1 : acquireForRender();
        if (acquired < 0) {
            records_[frame].status = FrameStatus::Skipped;
            ++skipped_;
            frameCount_ = frame + 1;
            continue;
        }
        const UINT i = static_cast<UINT>(acquired);
        ++seq;

        Commands& draw = drawCommands_[i];
        draw.begin();
        drawPattern(draw.list.Get(), i, frame);
        draw.submit(render_.direct.Get());
        HR(render_.direct->Signal(drawFence_.Get(), seq));

        // La cola COPY espera al dibujo y luego señala el fence compartido.
        Commands& copy = renderCopyCommands_[i];
        copy.begin();
        renderTimer_.start(copy.list.Get(), i);
        copy.list->CopyResource(sharedOnRender_[i].Get(), targets_[i].Get());
        renderTimer_.stop(copy.list.Get(), i);
        HR(render_.copy->Wait(drawFence_.Get(), seq));
        copy.submit(render_.copy.Get());
        HR(render_.copy->Signal(renderFenceOnRender_.Get(), seq));

        frameCount_ = frame + 1;
        {
            std::lock_guard lock(ringMutex_);
            slots_[i].seq = seq;
            slots_[i].frame = frame;
            slots_[i].state = SlotState::Pending;
        }
        SetEvent(submittedEvent_);
    }
    CloseHandle(timer);
}

// Toma el frame listo más nuevo y descarta los listos anteriores. Si no hay,
// pendingSeq es el valor más próximo que se puede esperar (0 = ninguno).
bool App::takeNewest(UINT& slot, UINT64& pendingSeq) {
    std::lock_guard lock(ringMutex_);
    const UINT64 rendered = renderFenceOnPresent_->GetCompletedValue();
    if (rendered == UINT64_MAX) throw std::runtime_error("fence compartido perdido");
    int newest = -1;
    pendingSeq = 0;
    for (UINT i = 0; i < kRing; ++i) {
        Slot& s = slots_[i];
        if (s.state != SlotState::Pending) continue;
        if (s.seq > rendered) {
            if (pendingSeq == 0 || s.seq < pendingSeq) pendingSeq = s.seq;
            continue;
        }
        records_[s.frame].renderCopyMs = renderTimer_.readMs(i);
        int discard = static_cast<int>(i);
        if (newest < 0 || s.seq > slots_[static_cast<UINT>(newest)].seq) std::swap(discard, newest);
        if (discard >= 0) {
            Slot& old = slots_[static_cast<UINT>(discard)];
            records_[old.frame].status = FrameStatus::Dropped;
            old.state = SlotState::Free;
            ++dropped_;
        }
    }
    if (newest < 0) return false;
    slot = static_cast<UINT>(newest);
    slots_[slot].state = SlotState::Reading;
    slots_[slot].releaseValue = ++releaseCounter_;
    return true;
}

void App::harvestPresentCopy(UINT local) {
    if (localValues_[local]) records_[localFrames_[local]].presentCopyMs = presentTimer_.readMs(local);
}

void App::present() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    int64_t lastPresent = 0;
    for (UINT64 count = 1; !stop_; ++count) {
        const HANDLE latency[] = {stopEvent_, latencyWaitable_};
        if (WaitForMultipleObjects(2, latency, FALSE, INFINITE) == WAIT_OBJECT_0) return;

        UINT slot = 0;
        for (UINT64 pendingSeq = 0; !takeNewest(slot, pendingSeq);) {
            if (pendingSeq) HR(renderFenceOnPresent_->SetEventOnCompletion(pendingSeq, frameReadyEvent_));
            const HANDLE frame[] = {stopEvent_, frameReadyEvent_, submittedEvent_};
            if (WaitForMultipleObjects(3, frame, FALSE, INFINITE) == WAIT_OBJECT_0) return;
        }

        // Entrada local: libre cuando la cola DIRECT terminó su blit anterior.
        const UINT local = static_cast<UINT>(count % kRing);
        while (localFence_->GetCompletedValue() < localValues_[local]) {
            HR(localFence_->SetEventOnCompletion(localValues_[local], localEvent_));
            const HANDLE done[] = {stopEvent_, localEvent_};
            if (WaitForMultipleObjects(2, done, FALSE, INFINITE) == WAIT_OBJECT_0) return;
        }
        harvestPresentCopy(local);

        // Compartida -> local. Al terminar señala releaseFence y el slot vuelve al productor.
        const UINT64 release = releaseCounter_;
        Commands& copy = presentCopyCommands_[local];
        copy.begin();
        presentTimer_.start(copy.list.Get(), local);
        copy.list->CopyResource(localTextures_[local].Get(), sharedOnPresent_[slot].Get());
        presentTimer_.stop(copy.list.Get(), local);
        // slots_[slot] está en Reading: el productor no toca seq ni frame hasta el Signal.
        const UINT64 seq = slots_[slot].seq;
        const size_t frame = slots_[slot].frame;
        HR(present_.copy->Wait(renderFenceOnPresent_.Get(), seq));
        copy.submit(present_.copy.Get());
        HR(present_.copy->Signal(releaseFenceOnPresent_.Get(), release));

        // Local -> backbuffer, después de la copia anterior.
        const UINT bb = swapchain_->GetCurrentBackBufferIndex();
        Commands& blit = blitCommands_[local];
        blit.begin();
        auto toCopy = transition(backbuffers_[bb].Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_DEST);
        blit.list->ResourceBarrier(1, &toCopy);
        blit.list->CopyResource(backbuffers_[bb].Get(), localTextures_[local].Get());
        auto toPresent = transition(backbuffers_[bb].Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PRESENT);
        blit.list->ResourceBarrier(1, &toPresent);
        HR(present_.direct->Wait(releaseFenceOnPresent_.Get(), release));
        blit.submit(present_.direct.Get());

        const int64_t now = qpcNow();
        HR(swapchain_->Present(options_.vsync ? 1 : 0, tearing_ ? DXGI_PRESENT_ALLOW_TEARING : 0));
        HR(present_.direct->Signal(localFence_.Get(), count));
        localValues_[local] = count;
        localFrames_[local] = frame;

        FrameRecord& r = records_[frame];
        r.status = FrameStatus::Presented;
        r.presentAtMs = ticksToMs(now - startQpc_);
        if (lastPresent) r.intervalMs = ticksToMs(now - lastPresent);
        lastPresent = now;
        ++presented_;
    }
}

void App::waitIdle(ID3D12Device* device, ID3D12CommandQueue* queue) {
    ComPtr<ID3D12Fence> fence;
    HR(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)));
    HR(queue->Signal(fence.Get(), 1));
    const HANDLE done = makeEvent(true);
    const HRESULT hr = fence->SetEventOnCompletion(1, done);
    const DWORD wait = SUCCEEDED(hr) ? WaitForSingleObject(done, 5000) : WAIT_FAILED;
    CloseHandle(done);
    if (wait != WAIT_OBJECT_0) throw std::runtime_error("una cola no terminó en 5 s");
}

void App::drainMessages() {
    drainD3D12(render_, "render", debugCounts_);
    drainD3D12(present_, "present", debugCounts_);
    drainDxgi(dxgiInfo_.Get(), dxgiNext_, debugCounts_);
}

void App::writeCsv() const {
    FILE* f = csvFile_;
    std::fputs(
        "frame,estado,copia_render_ms,copia_present_ms,present_ms,intervalo_llamada_present_cpu_ms,"
        "descartados_acumulados,saltados_acumulados\n",
        f);
    auto field = [f](double v) {
        if (v == kNoData) std::fputc(',', f);
        else std::fprintf(f, ",%.4f", v);
    };
    constexpr const char* names[] = {"sin_presentar", "presentado", "descartado", "saltado"};
    uint64_t dropped = 0, skipped = 0;
    for (size_t i = 0; i < frameCount_; ++i) {
        const FrameRecord& r = records_[i];
        if (r.status == FrameStatus::Dropped) ++dropped;
        if (r.status == FrameStatus::Skipped) ++skipped;
        std::fprintf(f, "%zu,%s", i, names[static_cast<size_t>(r.status)]);
        field(r.renderCopyMs);
        field(r.presentCopyMs);
        field(r.presentAtMs);
        field(r.intervalMs);
        std::fprintf(f, ",%llu,%llu\n", static_cast<unsigned long long>(dropped),
                     static_cast<unsigned long long>(skipped));
    }
    const bool bad = std::ferror(f) != 0;
    if (std::fclose(f) != 0 || bad) throw std::runtime_error("error al escribir el CSV");
}

void App::printSummary() const {
    auto stats = [this](const char* name, double FrameRecord::*field) {
        std::vector<double> v;
        for (size_t i = 0; i < frameCount_; ++i) {
            if (records_[i].*field != kNoData) v.push_back(records_[i].*field);
        }
        if (v.empty()) {
            std::printf("%-20s sin datos\n", name);
            return;
        }
        std::sort(v.begin(), v.end());
        double sum = 0.0;
        for (double x : v) sum += x;
        auto percentile = [&](double p) { return v[static_cast<size_t>(p * static_cast<double>(v.size() - 1))]; };
        std::printf("%-20s prom %7.3f  p50 %7.3f  p99 %7.3f  p99.9 %7.3f  max %7.3f ms\n", name,
                    sum / static_cast<double>(v.size()), percentile(0.5), percentile(0.99), percentile(0.999), v.back());
    };
    std::printf("\nframes %zu | presentados %llu | descartados %llu | saltados %llu\n", frameCount_.load(),
                static_cast<unsigned long long>(presented_.load()), static_cast<unsigned long long>(dropped_.load()),
                static_cast<unsigned long long>(skipped_.load()));
    stats("copia en render", &FrameRecord::renderCopyMs);
    stats("copia en present", &FrameRecord::presentCopyMs);
    stats("intervalo (CPU)", &FrameRecord::intervalMs);
    if (options_.debug) {
        std::printf("capa de depuración: %llu errores, %llu avisos\n",
                    static_cast<unsigned long long>(debugCounts_.errors),
                    static_cast<unsigned long long>(debugCounts_.warnings));
    }
}

int App::run() {
    // Se abre antes de medir: una ruta inválida no debe costar la corrida.
    if (_wfopen_s(&csvFile_, options_.csv.c_str(), L"w") || !csvFile_) {
        throw std::runtime_error("no se pudo crear el CSV; revisa la ruta y que no esté abierto");
    }
    createDevices();
    guarded("inicialización", [&] {
        createTransport();
        createWindow();
        createSwapchain();
        createFrameResources();
    });
    if (failed_) {
        drainMessages();
        return 1;
    }
    std::printf("%.3f fps, VSync %s, tearing %s. Esc para salir.\n", options_.fps, options_.vsync ? "sí" : "no",
                tearing_ ? "sí" : "no");
    ShowWindow(window_, SW_SHOW);
    SetForegroundWindow(window_);

    startQpc_ = qpcNow() + qpcFrequency() / 10;
    std::thread presenter([this] { guarded("present", [this] { present(); }); });
    std::thread producer([this] { guarded("render", [this] { produce(); }); });

    int64_t nextDrain = qpcNow() + qpcFrequency();
    while (!stop_) {
        MsgWaitForMultipleObjects(1, &stopEvent_, FALSE, 100, QS_ALLINPUT);
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        const int64_t now = qpcNow();
        if (now >= nextDrain) {
            drainMessages();
            nextDrain = now + qpcFrequency();
        }
        if (options_.seconds > 0.0 && ticksToMs(now - startQpc_) >= options_.seconds * 1000.0) requestStop();
    }
    producer.join();
    presenter.join();

    // Render antes que present: las copias de present esperan fences de render.
    guarded("cierre", [&] {
        waitIdle(render_.device.Get(), render_.direct.Get());
        waitIdle(render_.device.Get(), render_.copy.Get());
        waitIdle(present_.device.Get(), present_.copy.Get());
        waitIdle(present_.device.Get(), present_.direct.Get());
        for (UINT i = 0; i < kRing; ++i) harvestPresentCopy(i);
    });
    drainMessages();
    printSummary();
    writeCsv();
    std::printf("CSV: %ls\n", options_.csv.c_str());
    std::fflush(stdout);
    return failed_ || debugCounts_.errors ? 1 : 0;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    try {
        const Options options = parseOptions(argc, argv);
        if (options.list) {
            ComPtr<IDXGIFactory6> factory;
            HR(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)));
            const auto adapters = listAdapters(factory.Get());
            for (size_t i = 0; i < adapters.size(); ++i) printAdapter("", i, adapters[i]);
            return 0;
        }
        App app(options);
        const int code = app.run();
        // Prototipo: el proceso termina aquí y Windows libera ventana, handles y dispositivos.
        std::fflush(stdout);
        ExitProcess(static_cast<UINT>(code));
    } catch (const std::exception& e) {
        std::printf("ERROR: %s\n", e.what());
        return 1;
    }
}
