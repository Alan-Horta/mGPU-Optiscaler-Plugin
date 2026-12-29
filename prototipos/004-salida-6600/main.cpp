// Prototipo 004: salida por la GPU auxiliar. La principal dibuja; color, profundidad y
// vectores cruzan a la auxiliar, que trabaja lo que tardaría XeFG y presenta dos frames por
// cada uno del juego: el generado y el real. Nada vuelve a la principal. Parte del 003.
//
//   principal            auxiliar
//   dibujo -> ida ->| -> ida -> carga y generado -> generado -> real
//
// Dos rings. En ambos el dueño de un slot es:
//   Free    -> nadie.
//   Filling -> el hilo que graba y envía comandos.
//   Pending -> las GPUs, hasta que el fence "ready" llega a seq; desde ahí está listo y
//              la CPU puede entregarlo o descartarlo.
//   Reading -> la GPU consumidora, hasta que el fence "released" llega a releaseValue.
//
//   ring    ready        released
//   ida     outFence     auxInFence (copiado a local en la auxiliar)
//   par     workFence    shownFence (generado y real copiados a sus backbuffers)
//
// Lo que cuelga de un slot (texturas, allocators, timestamps, sumas) tiene su mismo dueño.
// Profundidad y vectores viajan en un buffer por slot de ida, en la misma lista y con los
// mismos fences que el color: los tres son siempre del mismo frame.

#include "pacing.h"

#include <windows.h>

#include <d3d12.h>
#include <d3dcompiler.h>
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
constexpr UINT kOut = 3;   // slots de ida
constexpr UINT kPairs = 4;  // slots de pares (generado, real)
constexpr UINT kBackbuffers = 3;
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

int64_t msToTicks(double ms) {
    return static_cast<int64_t>(ms * static_cast<double>(qpcFrequency()) / 1000.0);
}

HANDLE makeEvent(bool manualReset) {
    HANDLE h = CreateEventW(nullptr, manualReset, FALSE, nullptr);
    if (!h) throw std::runtime_error("CreateEvent falló");
    return h;
}

HANDLE makePreciseTimer() {
    const HANDLE h = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!h) throw std::runtime_error("CreateWaitableTimerEx falló");
    return h;
}

// ---------------------------------------------------------------- argumentos

struct Options {
    std::wstring render = L"3080";
    std::wstring aux = L"6600";
    double workMs = 0.0;
    double loadMs = 0.0;
    double alternateSeconds = 0.0;
    UINT loadParts = 64;
    bool extraData = true;     // profundidad y vectores
    double dataScale = 100.0;  // su tamaño por lado, en % del color
    bool verify = false;
    bool fault = false;
    double variation = 0.0;
    UINT workParts = 32;
    double fps = 60.0;
    double seconds = 0.0;  // 0 = hasta cerrar la ventana
    bool vsync = true;
    bool debug = false;
    bool list = false;
    std::wstring csv = L"frames.csv";
};

void printUsage() {
    std::puts(
        "salida004 [opciones]\n"
        "  --list             lista adaptadores y sale\n"
        "  --render <x>       dibuja: índice o parte del nombre (3080)\n"
        "  --aux <x>          recibe, genera y presenta: índice o parte del nombre (6600)\n"
        "  --trabajo <ms>     carga de cómputo por frame en la auxiliar (0)\n"
        "  --carga <ms>       carga de dibujo por frame en la principal, con lecturas de VRAM (0)\n"
        "  --datos <x>        todo = color, profundidad y vectores (por defecto); color = solo color\n"
        "  --escala <pct>     lado de profundidad y vectores frente al color, 25 a 100 (100)\n"
        "  --verificar        compara en cada frame lo enviado con lo recibido\n"
        "  --falla            no copia la profundidad en 1 de cada 100 frames: --verificar debe verlo\n"
        "  --alternar <s>     alterna tramos con y sin ida ni present, para comparar (0 = nunca)\n"
        "  --partes <n>       en cuántos dispatch se reparte --carga (64)\n"
        "  --partes-trabajo <n>  en cuántos pasos se reparte el trabajo de la auxiliar (32)\n"
        "  --variar <pct>     cuánto se adelanta o atrasa cada frame del juego, en % del periodo (0)\n"
        "  --fps <n>          ritmo base; en pantalla sale el doble (60)\n"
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
        else if (a == L"--aux") o.aux = next();
        else if (a == L"--trabajo") o.workMs = parseNumber(next());
        else if (a == L"--carga") o.loadMs = parseNumber(next());
        else if (a == L"--partes") o.loadParts = static_cast<UINT>(std::clamp(parseNumber(next()), 1.0, 4096.0));
        else if (a == L"--partes-trabajo") o.workParts = static_cast<UINT>(std::clamp(parseNumber(next()), 1.0, 1000.0));
        else if (a == L"--variar") o.variation = parseNumber(next());
        else if (a == L"--datos") {
            const std::wstring what = next();
            if (what != L"todo" && what != L"color") throw std::runtime_error("--datos: todo o color");
            o.extraData = what == L"todo";
        }
        else if (a == L"--escala") o.dataScale = parseNumber(next());
        else if (a == L"--verificar") o.verify = true;
        else if (a == L"--falla") o.fault = true;
        else if (a == L"--alternar") o.alternateSeconds = parseNumber(next());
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
    if (!(o.workMs >= 0.0 && o.workMs <= 100.0)) throw std::runtime_error("--trabajo debe estar entre 0 y 100");
    if (!(o.loadMs >= 0.0 && o.loadMs <= 100.0)) throw std::runtime_error("--carga debe estar entre 0 y 100");
    if (!(o.alternateSeconds >= 0.0 && o.alternateSeconds <= 3600.0)) throw std::runtime_error("--alternar fuera de rango");
    if (!(o.variation >= 0.0 && o.variation <= 45.0)) throw std::runtime_error("--variar debe estar entre 0 y 45");
    if (!(o.dataScale >= 25.0 && o.dataScale <= 100.0)) throw std::runtime_error("--escala debe estar entre 25 y 100");
    if (o.fault && !(o.verify && o.extraData)) throw std::runtime_error("--falla necesita --verificar y --datos todo");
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
    ComPtr<ID3D12CommandQueue> compute;
    ComPtr<ID3D12CommandQueue> copyOut;  // hacia la otra GPU
    ComPtr<ID3D12CommandQueue> copyIn;   // desde la otra GPU
    ComPtr<ID3D12InfoQueue> info;
    UINT64 nextMessage = 0;
};

ComPtr<ID3D12CommandQueue> makeQueue(ID3D12Device* device, D3D12_COMMAND_LIST_TYPE type,
                                     D3D12_COMMAND_QUEUE_PRIORITY priority = D3D12_COMMAND_QUEUE_PRIORITY_HIGH) {
    D3D12_COMMAND_QUEUE_DESC desc{};
    desc.Type = type;
    desc.Priority = priority;
    ComPtr<ID3D12CommandQueue> queue;
    HR(device->CreateCommandQueue(&desc, IID_PPV_ARGS(&queue)));
    return queue;
}

Gpu makeGpu(IDXGIAdapter1* adapter, bool debug, D3D12_COMMAND_QUEUE_PRIORITY compute = D3D12_COMMAND_QUEUE_PRIORITY_HIGH) {
    Gpu g;
    HR(D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&g.device)));
    // El dibujo hace de juego: prioridad normal. El resto, alta.
    g.direct = makeQueue(g.device.Get(), D3D12_COMMAND_LIST_TYPE_DIRECT, D3D12_COMMAND_QUEUE_PRIORITY_NORMAL);
    g.compute = makeQueue(g.device.Get(), D3D12_COMMAND_LIST_TYPE_COMPUTE, compute);
    g.copyOut = makeQueue(g.device.Get(), D3D12_COMMAND_LIST_TYPE_COPY);
    g.copyIn = makeQueue(g.device.Get(), D3D12_COMMAND_LIST_TYPE_COPY);
    if (debug) {
        HR(g.device.As(&g.info));
        HR(g.info->SetMessageCountLimit(~0ull));
        // Aviso de rendimiento esperado: el patrón se dibuja con clears de varios colores.
        D3D12_MESSAGE_ID deny[] = {D3D12_MESSAGE_ID_CLEARRENDERTARGETVIEW_MISMATCHINGCLEARVALUE};
        D3D12_INFO_QUEUE_FILTER filter{};
        filter.DenyList.NumIDs = 1;
        filter.DenyList.pIDList = deny;
        // Sin informativos: acumulados, leerlos atascaba la app cada segundo.
        D3D12_MESSAGE_SEVERITY severities[] = {D3D12_MESSAGE_SEVERITY_INFO, D3D12_MESSAGE_SEVERITY_MESSAGE};
        filter.DenyList.NumSeverities = 2;
        filter.DenyList.pSeverityList = severities;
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

D3D12_RESOURCE_DESC textureDesc(D3D12_RESOURCE_FLAGS flags, D3D12_TEXTURE_LAYOUT layout,
                                DXGI_FORMAT format = kFormat, UINT width = kWidth, UINT height = kHeight) {
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width = width;
    d.Height = height;
    d.DepthOrArraySize = 1;
    d.MipLevels = 1;
    d.Format = format;
    d.SampleDesc.Count = 1;
    d.Layout = layout;
    d.Flags = flags;
    return d;
}

D3D12_RESOURCE_DESC bufferDesc(UINT64 size, D3D12_RESOURCE_FLAGS flags) {
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    d.Width = size;
    d.Height = 1;
    d.DepthOrArraySize = 1;
    d.MipLevels = 1;
    d.SampleDesc.Count = 1;
    d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    d.Flags = flags;
    return d;
}

ComPtr<ID3D12Resource> makeLocalTexture(ID3D12Device* device, D3D12_RESOURCE_FLAGS flags,
                                        DXGI_FORMAT format = kFormat, UINT width = kWidth, UINT height = kHeight) {
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    const auto desc = textureDesc(flags, D3D12_TEXTURE_LAYOUT_UNKNOWN, format, width, height);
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

// Dos timestamps por entrada.
class GpuTimer {
public:
    void create(ID3D12Device* device, ID3D12CommandQueue* queue, UINT count) {
        const bool copy = queue->GetDesc().Type == D3D12_COMMAND_LIST_TYPE_COPY;
        D3D12_FEATURE_DATA_D3D12_OPTIONS3 options{};
        HR(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS3, &options, sizeof(options)));
        if (copy && !options.CopyQueueTimestampQueriesSupported) {
            std::puts("AVISO: sin timestamps en una cola COPY");
            return;
        }
        HR(queue->GetTimestampFrequency(&frequency_));
        D3D12_QUERY_HEAP_DESC qd{};
        qd.Type = copy ? D3D12_QUERY_HEAP_TYPE_COPY_QUEUE_TIMESTAMP : D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
        qd.Count = count * 2;
        HR(device->CreateQueryHeap(&qd, IID_PPV_ARGS(&heap_)));
        D3D12_HEAP_PROPERTIES hp{};
        hp.Type = D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC rd{};
        rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        rd.Width = count * 2 * sizeof(UINT64);
        rd.Height = 1;
        rd.DepthOrArraySize = 1;
        rd.MipLevels = 1;
        rd.SampleDesc.Count = 1;
        rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        HR(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                               IID_PPV_ARGS(&readback_)));
        void* p = nullptr;
        HR(readback_->Map(0, nullptr, &p));
        data_ = static_cast<const UINT64*>(p);
    }
    void start(ID3D12GraphicsCommandList* list, UINT i) {
        if (data_) list->EndQuery(heap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, i * 2);
    }
    void stop(ID3D12GraphicsCommandList* list, UINT i) {
        if (!data_) return;
        list->EndQuery(heap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, i * 2 + 1);
        list->ResolveQueryData(heap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, i * 2, 2, readback_.Get(),
                               i * 2 * sizeof(UINT64));
    }
    // Las lecturas, solo cuando el fence de esa entrada ya señaló.
    UINT64 frequency() const { return frequency_; }
    UINT64 startTicks(UINT i) const { return data_ ? data_[i * 2] : 0; }
    UINT64 endTicks(UINT i) const { return data_ ? data_[i * 2 + 1] : 0; }
    double toMs(UINT64 ticks) const { return 1000.0 * static_cast<double>(ticks) / static_cast<double>(frequency_); }
    double readMs(UINT i) const {
        if (!data_ || data_[i * 2 + 1] < data_[i * 2]) return kNoData;
        return toMs(data_[i * 2 + 1] - data_[i * 2]);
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

// -------------------------------------------------------------------- rings

UINT64 completed(ID3D12Fence* fence) {
    const UINT64 value = fence->GetCompletedValue();
    // UINT64_MAX significa dispositivo perdido, no trabajo terminado.
    if (value == UINT64_MAX) throw std::runtime_error("fence perdido");
    return value;
}

enum class SlotState { Free, Filling, Pending, Reading };

struct Slot {
    SlotState state = SlotState::Free;
    UINT64 seq = 0;           // valor del fence "ready" que lo completa
    UINT64 releaseValue = 0;  // valor del fence "released" que lo libera
    size_t frame = 0;
    bool skipConsumer = false;  // no se entrega: lo recupera acquire cuando la GPU termina
};

// Un productor y un consumidor. Solo se descarta un slot ya terminado por la GPU.
// onDrop(slot, frame) corre con el mutex tomado y debe ser breve.
template <UINT N>
class Ring {
public:
    void create(ID3D12Fence* ready, ID3D12Fence* released) {
        ready_ = ready;
        released_ = released;
        published_ = makeEvent(false);
    }
    HANDLE published() const { return published_; }

    // Slot en Filling: uno libre o, si no hay, el listo más viejo. -1 si las GPUs usan todos.
    template <class F>
    int acquire(F&& onDrop) {
        std::lock_guard lock(mutex_);
        const UINT64 released = completed(released_);
        const UINT64 ready = completed(ready_);
        int chosen = -1;
        for (UINT i = 0; i < N; ++i) {
            Slot& s = slots_[i];
            if (s.state == SlotState::Reading && released >= s.releaseValue) s.state = SlotState::Free;
            if (s.state == SlotState::Pending && s.skipConsumer && s.seq <= ready) {
                onDrop(i, s.frame);
                s.state = SlotState::Free;
            }
            if (s.state == SlotState::Free && chosen < 0) chosen = static_cast<int>(i);
        }
        if (chosen < 0) {
            for (UINT i = 0; i < N; ++i) {
                const Slot& s = slots_[i];
                if (s.state != SlotState::Pending || s.seq > ready) continue;
                if (chosen < 0 || s.seq < slots_[static_cast<UINT>(chosen)].seq) chosen = static_cast<int>(i);
            }
            if (chosen < 0) return -1;
            onDrop(static_cast<UINT>(chosen), slots_[static_cast<UINT>(chosen)].frame);
        }
        slots_[static_cast<UINT>(chosen)].state = SlotState::Filling;
        return chosen;
    }

    void publish(UINT i, UINT64 seq, size_t frame, bool skipConsumer = false) {
        {
            std::lock_guard lock(mutex_);
            slots_[i] = {SlotState::Pending, seq, 0, frame, skipConsumer};
        }
        SetEvent(published_);
    }

    // Pasa a Reading el listo más nuevo y descarta los anteriores. Queda libre cuando
    // "released" llega a releaseValue.
    template <class F>
    bool takeNewest(UINT64 releaseValue, UINT& slot, Slot& taken, F&& onDrop) {
        std::lock_guard lock(mutex_);
        const UINT64 ready = completed(ready_);
        int newest = -1;
        for (UINT i = 0; i < N; ++i) {
            if (slots_[i].state != SlotState::Pending || slots_[i].skipConsumer || slots_[i].seq > ready) continue;
            int older = static_cast<int>(i);
            if (newest < 0 || slots_[i].seq > slots_[static_cast<UINT>(newest)].seq) std::swap(older, newest);
            if (older < 0) continue;
            Slot& s = slots_[static_cast<UINT>(older)];
            onDrop(static_cast<UINT>(older), s.frame);
            s.state = SlotState::Free;
        }
        if (newest < 0) return false;
        slot = static_cast<UINT>(newest);
        slots_[slot].state = SlotState::Reading;
        slots_[slot].releaseValue = releaseValue;
        taken = slots_[slot];
        return true;
    }

    // Señala el evento cuando algún slot en uso por las GPUs pueda cambiar de estado.
    void notifyProgress(HANDLE event, bool includeReleases) {
        std::lock_guard lock(mutex_);
        UINT64 pending = UINT64_MAX, release = UINT64_MAX;
        for (const Slot& s : slots_) {
            if (s.state == SlotState::Pending && !s.skipConsumer) pending = std::min(pending, s.seq);
            if (s.state == SlotState::Reading) release = std::min(release, s.releaseValue);
        }
        if (pending != UINT64_MAX) HR(ready_->SetEventOnCompletion(pending, event));
        if (includeReleases && release != UINT64_MAX) HR(released_->SetEventOnCompletion(release, event));
    }

private:
    std::mutex mutex_;
    std::array<Slot, N> slots_;
    ID3D12Fence* ready_ = nullptr;
    ID3D12Fence* released_ = nullptr;
    HANDLE published_ = nullptr;
};

// ---------------------------------------------------------- carga de cómputo

// Ocupa la GPU un tiempo parecido al pedido. No toca la imagen. Con memory, además
// lee VRAM sin parar, como haría un juego.
class Workload {
public:
    void create(const Gpu& gpu, double targetMs, bool memory, UINT parts) {
        targetMs_ = targetMs;
        parts_ = parts;
        if (!enabled()) return;
        static constexpr char source[] =
            "cbuffer C : register(b0) { uint iterations; };\n"
            "RWByteAddressBuffer result : register(u0);\n"
            "[numthreads(64, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {\n"
            "  float4 v = float4(id.x, 1, 2, 3) * 0.001;\n"
            "  uint at = id.x * 4099;\n"
            "  [loop] for (uint i = 0; i < iterations; ++i) {\n"
            "    v = mad(v, 0.999, v.yzwx * 0.0005 + 0.25);\n"
            "#if MEMORY\n"
            "    v += asfloat(result.Load4((at & 0xFFFFFF) * 16) & 0x3FFFFFFF);\n"
            "    at = at * 1664525 + 1013904223;\n"
            "#endif\n"
            "  }\n"
            "  result.Store((id.x & 1023) * 4, asuint(dot(v, 1)));\n"
            "}\n";
        ComPtr<ID3DBlob> code, errors;
        const D3D_SHADER_MACRO macros[] = {{"MEMORY", memory ? "1" : "0"}, {nullptr, nullptr}};
        HR(D3DCompile(source, sizeof(source) - 1, nullptr, macros, nullptr, "main", "cs_5_0",
                      D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors));
        D3D12_ROOT_PARAMETER params[2]{};
        params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[0].Constants.Num32BitValues = 1;
        params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
        D3D12_ROOT_SIGNATURE_DESC rs{};
        rs.NumParameters = 2;
        rs.pParameters = params;
        ComPtr<ID3DBlob> blob;
        HR(D3D12SerializeRootSignature(&rs, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &errors));
        HR(gpu.device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root_)));
        D3D12_COMPUTE_PIPELINE_STATE_DESC pd{};
        pd.pRootSignature = root_.Get();
        pd.CS = {code->GetBufferPointer(), code->GetBufferSize()};
        HR(gpu.device->CreateComputePipelineState(&pd, IID_PPV_ARGS(&pipeline_)));
        D3D12_HEAP_PROPERTIES hp{};
        hp.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC rd{};
        rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        rd.Width = memory ? 256ull << 20 : 4096;
        rd.Height = 1;
        rd.DepthOrArraySize = 1;
        rd.MipLevels = 1;
        rd.SampleDesc.Count = 1;
        rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        HR(gpu.device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COMMON, nullptr,
                                               IID_PPV_ARGS(&result_)));
    }
    bool enabled() const { return targetMs_ > 0.0; }
    UINT iterationsPerDispatch() const { return std::max(1u, iterations_ / parts_); }
    void record(ID3D12GraphicsCommandList* list) const {
        if (!enabled()) return;
        list->SetComputeRootSignature(root_.Get());
        list->SetPipelineState(pipeline_.Get());
        list->SetComputeRoot32BitConstant(0, iterationsPerDispatch(), 0);
        list->SetComputeRootUnorderedAccessView(1, result_->GetGPUVirtualAddress());
        D3D12_RESOURCE_BARRIER uav{};
        uav.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
        uav.UAV.pResource = result_.Get();
        for (UINT i = 0; i < parts_; ++i) {
            if (i) list->ResourceBarrier(1, &uav);
            list->Dispatch(1024, 1, 1);
        }
    }
    // Corrige la carga con lo medido: los relojes de la GPU cambian durante la corrida.
    // La medida llega con uno o dos frames de retraso: en marcha, gain debe ser pequeño.
    void adjust(double measuredMs, double gain) {
        if (!enabled() || measuredMs <= 0.0) return;
        const double factor = 1.0 + gain * (std::clamp(targetMs_ / measuredMs, 0.25, 4.0) - 1.0);
        iterations_ = static_cast<UINT>(std::clamp(iterations_ * factor, 16.0, 50'000'000.0));
    }

private:
    double targetMs_ = 0.0;
    UINT parts_ = 1;
    std::atomic<UINT> iterations_{500};
    ComPtr<ID3D12RootSignature> root_;
    ComPtr<ID3D12PipelineState> pipeline_;
    ComPtr<ID3D12Resource> result_;
};

// ------------------------------------------------- profundidad, vectores y sumas

// Dónde va cada dato dentro del buffer de un slot. Igual en las dos GPUs.
struct DataLayout {
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT depth{}, motion{};
    UINT64 bytes = 0;

    void create(ID3D12Device* device, UINT width, UINT height) {
        UINT64 size = 0;
        const auto d = textureDesc(D3D12_RESOURCE_FLAG_NONE, D3D12_TEXTURE_LAYOUT_UNKNOWN, DXGI_FORMAT_R32_FLOAT, width, height);
        const auto m = textureDesc(D3D12_RESOURCE_FLAG_NONE, D3D12_TEXTURE_LAYOUT_UNKNOWN, DXGI_FORMAT_R16G16_FLOAT, width, height);
        constexpr UINT64 align = D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT;
        device->GetCopyableFootprints(&d, 0, 1, 0, &depth, nullptr, nullptr, &size);
        const UINT64 offset = (size + align - 1) / align * align;
        device->GetCopyableFootprints(&m, 0, 1, offset, &motion, nullptr, nullptr, &size);
        bytes = (offset + size + align - 1) / align * align;
    }
};

void copyData(ID3D12GraphicsCommandList* list, ID3D12Resource* buffer, const D3D12_PLACED_SUBRESOURCE_FOOTPRINT& where,
              ID3D12Resource* texture, bool toBuffer) {
    D3D12_TEXTURE_COPY_LOCATION b{}, t{};
    b.pResource = buffer;
    b.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    b.PlacedFootprint = where;
    t.pResource = texture;
    t.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    list->CopyTextureRegion(toBuffer ? &b : &t, 0, 0, 0, toBuffer ? &t : &b, nullptr);
}

using Sums = std::array<UINT, 3>;  // color, profundidad, vectores

// Una por GPU. Rellena profundidad y vectores con ruido que cambia en cada frame y suma
// el contenido de los tres datos ponderado por posición: si algo llega cambiado, movido
// o de otro frame, la suma no coincide.
class DataShaders {
public:
    void create(ID3D12Device* device, UINT slots) {
        static constexpr char source[] =
            "cbuffer C : register(b0) { uint frame; };\n"
            "Texture2D<float4> color : register(t0);\n"
            "Texture2D<float> depth : register(t1);\n"
            "Texture2D<float2> motion : register(t2);\n"
            "RWTexture2D<float> depthOut : register(u1);\n"
            "RWTexture2D<float2> motionOut : register(u2);\n"
            "RWByteAddressBuffer sums : register(u0);\n"
            "uint hash(uint x) { x = (x ^ (x >> 16)) * 0x7feb352d; x = (x ^ (x >> 15)) * 0x846ca68b; return x ^ (x >> 16); }\n"
            // Solo floats normales: ni NaN ni denormales, que la GPU puede alterar.
            "uint normalHalf(uint h) { return (h & 0x83FF) | ((1 + ((h >> 10) & 31) % 30) << 10); }\n"
            "[numthreads(8, 8, 1)] void fill(uint3 p : SV_DispatchThreadID) {\n"
            "  uint h = hash(p.x + p.y * 8192 + frame * 0x9E3779B1);\n"
            "  depthOut[p.xy] = asfloat(0x3F000000 | (h & 0x7FFFFF));\n"
            "  h = hash(h);\n"
            "  motionOut[p.xy] = f16tof32(uint2(normalHalf(h & 0xFFFF), normalHalf(h >> 16)));\n"
            "}\n"
            "[numthreads(1, 1, 1)] void clear() { sums.Store3(0, uint3(0, 0, 0)); }\n"
            "groupshared uint3 total;\n"
            "[numthreads(16, 16, 1)] void sum(uint3 p : SV_DispatchThreadID, uint i : SV_GroupIndex) {\n"
            "  if (i == 0) total = 0;\n"
            "  GroupMemoryBarrierWithGroupSync();\n"
            // Fuera de la textura, Load da 0 y no suma.
            "  uint4 c = uint4(color.Load(int3(p.xy, 0)) * 255.0 + 0.5);\n"
            "  uint2 m = f32tof16(motion.Load(int3(p.xy, 0)));\n"
            "  uint3 v = uint3(c.r | c.g << 8 | c.b << 16 | c.a << 24, asuint(depth.Load(int3(p.xy, 0))), m.x | m.y << 16);\n"
            "  v *= hash(p.x + p.y * 8192) | 1;\n"
            "  InterlockedAdd(total.x, v.x); InterlockedAdd(total.y, v.y); InterlockedAdd(total.z, v.z);\n"
            "  GroupMemoryBarrierWithGroupSync();\n"
            "  if (i == 0) { uint o; sums.InterlockedAdd(0, total.x, o); sums.InterlockedAdd(4, total.y, o); sums.InterlockedAdd(8, total.z, o); }\n"
            "}\n";
        D3D12_DESCRIPTOR_RANGE srv{}, uav{};
        srv.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        srv.NumDescriptors = 3;
        uav.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
        uav.NumDescriptors = 2;
        uav.BaseShaderRegister = 1;
        D3D12_ROOT_PARAMETER params[4]{};
        params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[0].Constants.Num32BitValues = 1;
        params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[1].DescriptorTable = {1, &srv};
        params[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[2].DescriptorTable = {1, &uav};
        params[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
        D3D12_ROOT_SIGNATURE_DESC rs{};
        rs.NumParameters = 4;
        rs.pParameters = params;
        ComPtr<ID3DBlob> blob, errors;
        HR(D3D12SerializeRootSignature(&rs, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &errors));
        HR(device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root_)));
        const auto compile = [&](const char* entry, ComPtr<ID3D12PipelineState>& pipeline) {
            ComPtr<ID3DBlob> code;
            const HRESULT hr = D3DCompile(source, sizeof(source) - 1, nullptr, nullptr, nullptr, entry, "cs_5_0",
                                          D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, errors.ReleaseAndGetAddressOf());
            if (FAILED(hr) && errors) std::printf("%s\n", static_cast<const char*>(errors->GetBufferPointer()));
            check(hr, entry);
            D3D12_COMPUTE_PIPELINE_STATE_DESC pd{};
            pd.pRootSignature = root_.Get();
            pd.CS = {code->GetBufferPointer(), code->GetBufferSize()};
            HR(device->CreateComputePipelineState(&pd, IID_PPV_ARGS(&pipeline)));
        };
        compile("fill", fill_);
        compile("clear", clear_);
        compile("sum", sum_);

        D3D12_DESCRIPTOR_HEAP_DESC hd{};
        hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        hd.NumDescriptors = slots * kPerSlot;
        hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        HR(device->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heap_)));
        step_ = device->GetDescriptorHandleIncrementSize(hd.Type);

        D3D12_HEAP_PROPERTIES hp{};
        hp.Type = D3D12_HEAP_TYPE_DEFAULT;
        const auto local = bufferDesc(kSumBytes, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
        sums_.resize(slots);
        for (auto& b : sums_) {
            HR(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &local, D3D12_RESOURCE_STATE_COMMON, nullptr,
                                               IID_PPV_ARGS(&b)));
        }
        hp.Type = D3D12_HEAP_TYPE_READBACK;
        const auto back = bufferDesc(kSumBytes * slots, D3D12_RESOURCE_FLAG_NONE);
        HR(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &back, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                           IID_PPV_ARGS(&readback_)));
        void* p = nullptr;
        HR(readback_->Map(0, nullptr, &p));
        data_ = static_cast<const UINT*>(p);
    }
    // Sin profundidad ni vectores quedan descriptores nulos, que se leen como 0.
    void bind(ID3D12Device* device, UINT slot, ID3D12Resource* color, ID3D12Resource* depth, ID3D12Resource* motion,
              bool writable) {
        const DXGI_FORMAT formats[] = {kFormat, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R16G16_FLOAT};
        ID3D12Resource* const textures[] = {color, depth, motion};
        for (UINT k = 0; k < 3; ++k) {
            D3D12_SHADER_RESOURCE_VIEW_DESC sd{};
            sd.Format = formats[k];
            sd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            sd.Texture2D.MipLevels = 1;
            D3D12_CPU_DESCRIPTOR_HANDLE h = heap_->GetCPUDescriptorHandleForHeapStart();
            h.ptr += static_cast<SIZE_T>(slot * kPerSlot + k) * step_;
            device->CreateShaderResourceView(textures[k], &sd, h);
            if (!writable || k == 0) continue;
            h.ptr += static_cast<SIZE_T>(2) * step_;
            device->CreateUnorderedAccessView(textures[k], nullptr, nullptr, h);
        }
    }
    void recordFill(ID3D12GraphicsCommandList* list, UINT slot, UINT frame, ID3D12Resource* depth, ID3D12Resource* motion,
                    UINT width, UINT height) {
        begin(list);
        const D3D12_RESOURCE_BARRIER toWrite[] = {
            transition(depth, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_UNORDERED_ACCESS),
            transition(motion, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_UNORDERED_ACCESS)};
        list->ResourceBarrier(2, toWrite);
        list->SetPipelineState(fill_.Get());
        list->SetComputeRoot32BitConstant(0, frame, 0);
        list->SetComputeRootDescriptorTable(2, table(slot * kPerSlot + 3));
        list->Dispatch((width + 7) / 8, (height + 7) / 8, 1);
        const D3D12_RESOURCE_BARRIER toCommon[] = {
            transition(depth, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COMMON),
            transition(motion, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COMMON)};
        list->ResourceBarrier(2, toCommon);
    }
    // Las texturas llegan en COMMON y se leen por promoción implícita.
    void recordSum(ID3D12GraphicsCommandList* list, UINT slot) {
        begin(list);
        ID3D12Resource* buffer = sums_[slot].Get();
        D3D12_RESOURCE_BARRIER uav{};
        uav.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
        uav.UAV.pResource = buffer;
        list->SetComputeRootDescriptorTable(1, table(slot * kPerSlot));
        list->SetComputeRootUnorderedAccessView(3, buffer->GetGPUVirtualAddress());
        list->SetPipelineState(clear_.Get());
        list->Dispatch(1, 1, 1);
        list->ResourceBarrier(1, &uav);
        list->SetPipelineState(sum_.Get());
        list->Dispatch((kWidth + 15) / 16, (kHeight + 15) / 16, 1);
        const auto toCopy = transition(buffer, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
        list->ResourceBarrier(1, &toCopy);
        list->CopyBufferRegion(readback_.Get(), slot * kSumBytes, buffer, 0, sizeof(Sums));
    }
    // Solo cuando el fence de ese slot ya señaló.
    Sums read(UINT slot) const {
        const UINT* p = data_ + slot * (kSumBytes / sizeof(UINT));
        return {p[0], p[1], p[2]};
    }

private:
    static constexpr UINT kPerSlot = 5;  // SRV: color, profundidad, vectores; UAV: profundidad, vectores
    static constexpr UINT kSumBytes = 256;
    void begin(ID3D12GraphicsCommandList* list) {
        ID3D12DescriptorHeap* heaps[] = {heap_.Get()};
        list->SetDescriptorHeaps(1, heaps);
        list->SetComputeRootSignature(root_.Get());
    }
    D3D12_GPU_DESCRIPTOR_HANDLE table(UINT index) const {
        D3D12_GPU_DESCRIPTOR_HANDLE h = heap_->GetGPUDescriptorHandleForHeapStart();
        h.ptr += static_cast<UINT64>(index) * step_;
        return h;
    }
    ComPtr<ID3D12RootSignature> root_;
    ComPtr<ID3D12PipelineState> fill_, clear_, sum_;
    ComPtr<ID3D12DescriptorHeap> heap_;
    UINT step_ = 0;
    std::vector<ComPtr<ID3D12Resource>> sums_;
    ComPtr<ID3D12Resource> readback_;
    const UINT* data_ = nullptr;
};

// ------------------------------------------------------------- frame generado

// Imita el resultado de XeFG: copia el real con la barra a medio camino. No interpola.
class GeneratedImage {
public:
    void create(ID3D12Device* device, UINT slots) {
        static constexpr char source[] =
            "cbuffer C : register(b0) { uint realX, middleX, barWidth, width; };\n"
            "Texture2D<float4> real : register(t0);\n"
            "RWTexture2D<unorm float4> generated : register(u0);\n"
            "bool inBar(uint x, uint at) { return (x + width - at) % width < barWidth; }\n"
            "[numthreads(8, 8, 1)] void main(uint3 p : SV_DispatchThreadID) {\n"
            "  float4 c = real.Load(int3(p.xy, 0));\n"
            "  bool digit = c.r > 0.9 && c.b < 0.5;\n"
            "  if (!digit && inBar(p.x, realX)) c = real.Load(int3((realX + barWidth + 8) % width, 0, 0));\n"
            "  if (!digit && inBar(p.x, middleX)) c = 1;\n"
            "  generated[p.xy] = c;\n"
            "}\n";
        D3D12_DESCRIPTOR_RANGE ranges[2]{};
        ranges[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        ranges[0].NumDescriptors = 1;
        ranges[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
        ranges[1].NumDescriptors = 1;
        ranges[1].OffsetInDescriptorsFromTableStart = 1;
        D3D12_ROOT_PARAMETER params[2]{};
        params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[0].Constants.Num32BitValues = 4;
        params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[1].DescriptorTable = {2, ranges};
        D3D12_ROOT_SIGNATURE_DESC rs{};
        rs.NumParameters = 2;
        rs.pParameters = params;
        ComPtr<ID3DBlob> blob, code, errors;
        HR(D3D12SerializeRootSignature(&rs, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &errors));
        HR(device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root_)));
        const HRESULT hr = D3DCompile(source, sizeof(source) - 1, nullptr, nullptr, nullptr, "main", "cs_5_0",
                                      D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, errors.ReleaseAndGetAddressOf());
        if (FAILED(hr) && errors) std::printf("%s\n", static_cast<const char*>(errors->GetBufferPointer()));
        check(hr, "shader del generado");
        D3D12_COMPUTE_PIPELINE_STATE_DESC pd{};
        pd.pRootSignature = root_.Get();
        pd.CS = {code->GetBufferPointer(), code->GetBufferSize()};
        HR(device->CreateComputePipelineState(&pd, IID_PPV_ARGS(&pipeline_)));
        D3D12_DESCRIPTOR_HEAP_DESC hd{};
        hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        hd.NumDescriptors = slots * 2;
        hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        HR(device->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heap_)));
        step_ = device->GetDescriptorHandleIncrementSize(hd.Type);
    }
    void bind(ID3D12Device* device, UINT slot, ID3D12Resource* real, ID3D12Resource* generated) {
        D3D12_CPU_DESCRIPTOR_HANDLE h = heap_->GetCPUDescriptorHandleForHeapStart();
        h.ptr += static_cast<SIZE_T>(slot * 2) * step_;
        device->CreateShaderResourceView(real, nullptr, h);
        h.ptr += step_;
        device->CreateUnorderedAccessView(generated, nullptr, nullptr, h);
    }
    // real llega en COMMON y se lee por promoción implícita; generated vuelve a COMMON.
    void record(ID3D12GraphicsCommandList* list, UINT slot, ID3D12Resource* generated, UINT realX, UINT middleX) {
        ID3D12DescriptorHeap* heaps[] = {heap_.Get()};
        list->SetDescriptorHeaps(1, heaps);
        list->SetComputeRootSignature(root_.Get());
        list->SetPipelineState(pipeline_.Get());
        const UINT constants[] = {realX, middleX, static_cast<UINT>(kBarWidth), kWidth};
        list->SetComputeRoot32BitConstants(0, 4, constants, 0);
        D3D12_GPU_DESCRIPTOR_HANDLE h = heap_->GetGPUDescriptorHandleForHeapStart();
        h.ptr += static_cast<UINT64>(slot * 2) * step_;
        list->SetComputeRootDescriptorTable(1, h);
        const auto toWrite = transition(generated, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        list->ResourceBarrier(1, &toWrite);
        list->Dispatch((kWidth + 7) / 8, (kHeight + 7) / 8, 1);
        const auto toCommon = transition(generated, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COMMON);
        list->ResourceBarrier(1, &toCommon);
    }

private:
    ComPtr<ID3D12RootSignature> root_;
    ComPtr<ID3D12PipelineState> pipeline_;
    ComPtr<ID3D12DescriptorHeap> heap_;
    UINT step_ = 0;
};

// --------------------------------------------------------------------- app

enum class FrameStatus : uint8_t { NotPresented, Presented, DroppedOut, DroppedPair, Skipped, DrawOnly, RealOnly };

struct FrameRecord {
    FrameStatus status = FrameStatus::NotPresented;
    double drawIntervalMs = kNoData;  // entre comienzos de dibujo, reloj de la GPU principal
    double drawMs = kNoData;
    double prepareMs = kNoData;  // relleno sintético y sumas: retrasa la ida, un juego no lo tendría
    double outRenderMs = kNoData;
    double outAuxMs = kNoData;
    double workMs = kNoData;
    double blitGeneratedMs = kNoData;
    double blitRealMs = kNoData;
    double scheduledMs = 0.0;  // hora prevista del dibujo; de ella sale la posición de la barra
    double startAtMs = kNoData;
    double readyAtMs = kNoData;      // fin del trabajo en la auxiliar, pasado al reloj de la CPU
    double takenAtMs = kNoData;      // el presentador tomó el par
    double generatedAtMs = kNoData;  // llamadas a Present
    double realAtMs = kNoData;
    double delayMs = kNoData;        // retraso elegido por el pacer
    double generatedLateMs = kNoData;  // Present frente a lo planeado
    double realLateMs = kNoData;
    double latencyMs = kNoData;      // del inicio del dibujo al Present del real
    double toGeneratedMs = kNoData;  // intervalo real anterior -> este generado (o real, si no hay)
    double toRealMs = kNoData;       // intervalo generado -> real
    Sums sent{}, received{};
    bool compared = false;
};

class App {
public:
    explicit App(const Options& options) : options_(options) { stopEvent_ = makeEvent(true); }
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    int run();

private:
    void createDevices();
    void createTransport();
    void createWindow();
    void createSwapchain();
    void createFrameResources();
    void calibrateWorkloads();
    void drawPattern(ID3D12GraphicsCommandList* list, UINT slot, uint64_t frame);
    void produce();
    void generate();
    void present();
    void harvestOut(UINT slot, size_t frame);
    void harvestPair(UINT slot, size_t frame);
    void harvestBlit(UINT slot);
    bool waitUntil(HANDLE timer, int64_t deadline);
    LONG barX(double ms) const {
        return static_cast<LONG>(static_cast<uint64_t>(ms * kBarSpeed / 1000.0 + 0.5) % kWidth);
    }
    double schedule(size_t frame) const;
    bool waitFence(ID3D12Fence* fence, UINT64 value, HANDLE event);
    void waitIdle(ID3D12Device* device, ID3D12CommandQueue* queue);
    void requestStop() {
        stop_ = true;
        SetEvent(stopEvent_);
    }
    // Tramo de --alternar al que pertenece un frame, según su hora prevista.
    uint64_t segmentOf(size_t frame) const {
        if (options_.alternateSeconds <= 0.0) return 0;
        return static_cast<uint64_t>(static_cast<double>(frame) / options_.fps / options_.alternateSeconds);
    }
    bool isDrawOnly(size_t frame) const { return segmentOf(frame) % 2 == 1; }
    void drainMessages();
    void writeCsv() const;
    void printSummary() const;
    size_t verifyData() const;
    bool isFaulty(size_t frame) const { return options_.fault && frame % 100 == 50; }
    static LRESULT CALLBACK windowProc(HWND, UINT, WPARAM, LPARAM);

    template <class F>
    void guarded(const char* name, F&& body) {
        try {
            body();
        } catch (const std::exception& e) {
            std::printf("ERROR en %s: %s\n", name, e.what());
            for (const Gpu* g : {&render_, &aux_}) {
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
    Gpu render_, aux_;
    ComPtr<ID3D12CommandQueue> presentQueue_;  // DIRECT, en la auxiliar
    RECT windowRect_{0, 0, static_cast<LONG>(kWidth), static_cast<LONG>(kHeight)};
    HWND window_ = nullptr;

    ComPtr<ID3D12Heap> outHeapOnRender_, outHeapOnAux_;
    std::array<ComPtr<ID3D12Resource>, kOut> outOnRender_, outOnAux_;

    // Profundidad y vectores: un buffer compartido por slot de ida, texturas locales a cada lado.
    UINT dataWidth_ = 0, dataHeight_ = 0;
    DataLayout layout_;
    ComPtr<ID3D12Heap> dataHeapOnRender_, dataHeapOnAux_;
    std::array<ComPtr<ID3D12Resource>, kOut> dataOnRender_, dataOnAux_, depth_, motion_;
    std::array<ComPtr<ID3D12Resource>, kPairs> auxDepth_, auxMotion_;
    DataShaders renderData_, auxData_;
    GeneratedImage generatedImage_;

    // Fences en el orden del recorrido. Solo outFence cruza de GPU.
    ComPtr<ID3D12Fence> drawFence_;                      // render: dibujo terminado
    ComPtr<ID3D12Fence> outFence_, outFenceOnAux_;       // render -> aux: ida escrita en el heap
    ComPtr<ID3D12Fence> auxInFence_;                     // aux: ida copiada a local; libera el slot de ida
    ComPtr<ID3D12Fence> workFence_;                      // aux: carga y generado terminados
    ComPtr<ID3D12Fence> shownFence_;                     // aux: par copiado a los backbuffers; libera su slot

    Ring<kOut> outRing_;    // hilo render -> hilo generador
    Ring<kPairs> pairRing_;  // hilo generador -> hilo presentador

    // Por slot de ida.
    std::array<ComPtr<ID3D12Resource>, kOut> targets_;
    ComPtr<ID3D12DescriptorHeap> rtvHeap_;
    UINT rtvStep_ = 0;
    std::array<Commands, kOut> drawCommands_, outCommands_;
    GpuTimer drawTimer_, prepareTimer_, outTimer_;
    std::vector<D3D12_RECT> digitRects_;

    // Por slot de par: vive desde que el generador lo toma hasta que termina el blit del real.
    std::array<ComPtr<ID3D12Resource>, kPairs> auxTextures_, generated_;
    std::array<Commands, kPairs> auxInCommands_, workCommands_;
    std::array<Commands, kPairs * 2> blitCommands_;  // par: generado; impar: real
    GpuTimer auxInTimer_, workTimer_, blitTimer_;
    Workload workload_;  // en la auxiliar, sigue el tiempo pedido
    Workload gameLoad_;  // en la principal, fija tras calibrar: así se ve si las copias la alargan

    ComPtr<IDXGISwapChain3> swapchain_;
    std::array<ComPtr<ID3D12Resource>, kBackbuffers> backbuffers_;
    HANDLE latencyWaitable_ = nullptr;
    bool tearing_ = false;

    std::vector<FrameRecord> records_;      // tamaño fijo; cada entrada la escribe el dueño del frame
    std::vector<UINT64> drawStartTicks_;    // igual que records_
    static constexpr size_t kNoFrame = ~size_t{0};
    std::array<std::atomic<size_t>, kPairs> blitFrames_;  // frame cuyo blit usó el slot; lo pone el presentador
    std::atomic<size_t> frameCount_{0};
    int64_t startQpc_ = 0;
    FILE* csvFile_ = nullptr;

    std::atomic<bool> stop_{false}, failed_{false};
    HANDLE stopEvent_ = nullptr;
};

void App::createDevices() {
    if (options_.debug) {
        ComPtr<ID3D12Debug> debug;
        HR(D3D12GetDebugInterface(IID_PPV_ARGS(&debug)));
        debug->EnableDebugLayer();
        HR(DXGIGetDebugInterface1(0, IID_PPV_ARGS(&dxgiInfo_)));
        HR(dxgiInfo_->SetMessageCountLimit(DXGI_DEBUG_DXGI, ~0ull));
        DXGI_INFO_QUEUE_MESSAGE_SEVERITY severities[] = {DXGI_INFO_QUEUE_MESSAGE_SEVERITY_INFO,
                                                         DXGI_INFO_QUEUE_MESSAGE_SEVERITY_MESSAGE};
        DXGI_INFO_QUEUE_FILTER filter{};
        filter.DenyList.NumSeverities = 2;
        filter.DenyList.pSeverityList = severities;
        HR(dxgiInfo_->PushStorageFilter(DXGI_DEBUG_DXGI, &filter));
    }
    HR(CreateDXGIFactory2(options_.debug ? DXGI_CREATE_FACTORY_DEBUG : 0, IID_PPV_ARGS(&factory_)));
    const auto adapters = listAdapters(factory_.Get());
    const size_t r = findAdapter(adapters, options_.render);
    const size_t x = findAdapter(adapters, options_.aux);
    if (r == x) throw std::runtime_error("--render y --aux deben ser adaptadores distintos");
    printAdapter("DIBUJA           ", r, adapters[r]);
    printAdapter("GENERA Y PRESENTA", x, adapters[x]);
    if (adapters[x].outputs.empty()) {
        std::puts("AVISO: el monitor no está en la GPU que presenta; estos tiempos de pantalla no valen como medición.");
    } else {
        windowRect_ = adapters[x].outputs[0].DesktopCoordinates;
    }
    const LONG w = windowRect_.right - windowRect_.left, h = windowRect_.bottom - windowRect_.top;
    if (w != static_cast<LONG>(kWidth) || h != static_cast<LONG>(kHeight)) {
        std::printf("AVISO: la salida es %ldx%ld; la imagen de %ux%u se escalará.\n", w, h, kWidth, kHeight);
    }
    render_ = makeGpu(adapters[r].adapter.Get(), options_.debug);
    aux_ = makeGpu(adapters[x].adapter.Get(), options_.debug, D3D12_COMMAND_QUEUE_PRIORITY_NORMAL);
    presentQueue_ = makeQueue(aux_.device.Get(), D3D12_COMMAND_LIST_TYPE_DIRECT);
}

void App::createTransport() {
    const auto desc = textureDesc(D3D12_RESOURCE_FLAG_ALLOW_CROSS_ADAPTER, D3D12_TEXTURE_LAYOUT_ROW_MAJOR);
    const auto ri = render_.device->GetResourceAllocationInfo(0, 1, &desc);
    const auto xi = aux_.device->GetResourceAllocationInfo(0, 1, &desc);
    if (ri.SizeInBytes == UINT64_MAX || xi.SizeInBytes == UINT64_MAX) {
        throw std::runtime_error("un driver rechaza la textura row-major entre adaptadores");
    }
    const UINT64 alignment = std::max(ri.Alignment, xi.Alignment);
    const UINT64 stride = (std::max(ri.SizeInBytes, xi.SizeInBytes) + alignment - 1) / alignment * alignment;

    auto createHeap = [&](UINT64 bytes, ComPtr<ID3D12Heap>& onRender, ComPtr<ID3D12Heap>& onAux) {
        D3D12_HEAP_DESC hd{};
        hd.SizeInBytes = bytes;
        hd.Properties.Type = D3D12_HEAP_TYPE_DEFAULT;
        hd.Alignment = alignment;
        hd.Flags = D3D12_HEAP_FLAG_SHARED | D3D12_HEAP_FLAG_SHARED_CROSS_ADAPTER;
        HR(render_.device->CreateHeap(&hd, IID_PPV_ARGS(&onRender)));
        HANDLE handle = nullptr;
        HR(render_.device->CreateSharedHandle(onRender.Get(), nullptr, GENERIC_ALL, nullptr, &handle));
        const HRESULT hr = aux_.device->OpenSharedHandle(handle, IID_PPV_ARGS(&onAux));
        CloseHandle(handle);
        check(hr, "aux: OpenSharedHandle(heap)");
    };
    createHeap(stride * kOut, outHeapOnRender_, outHeapOnAux_);

    auto place = [&](const Gpu& gpu, ID3D12Heap* heap, UINT index, ComPtr<ID3D12Resource>& resource) {
        HR(gpu.device->CreatePlacedResource(heap, stride * index, &desc, D3D12_RESOURCE_STATE_COMMON, nullptr,
                                            IID_PPV_ARGS(&resource)));
    };
    for (UINT i = 0; i < kOut; ++i) {
        place(render_, outHeapOnRender_.Get(), i, outOnRender_[i]);
        place(aux_, outHeapOnAux_.Get(), i, outOnAux_[i]);
    }
    dataWidth_ = static_cast<UINT>(kWidth * options_.dataScale / 100.0 + 0.5);
    dataHeight_ = static_cast<UINT>(kHeight * options_.dataScale / 100.0 + 0.5);
    if (options_.extraData) {
        layout_.create(render_.device.Get(), dataWidth_, dataHeight_);
        const auto buffer = bufferDesc(layout_.bytes, D3D12_RESOURCE_FLAG_ALLOW_CROSS_ADAPTER);
        createHeap(layout_.bytes * kOut, dataHeapOnRender_, dataHeapOnAux_);
        for (UINT i = 0; i < kOut; ++i) {
            HR(render_.device->CreatePlacedResource(dataHeapOnRender_.Get(), layout_.bytes * i, &buffer,
                                                    D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&dataOnRender_[i])));
            HR(aux_.device->CreatePlacedResource(dataHeapOnAux_.Get(), layout_.bytes * i, &buffer,
                                                 D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&dataOnAux_[i])));
        }
    }
    std::printf("ida por frame: color %.1f MB, profundidad y vectores %.1f MB (%ux%u)\n", stride / 1e6,
                options_.extraData ? layout_.bytes / 1e6 : 0.0, options_.extraData ? dataWidth_ : 0,
                options_.extraData ? dataHeight_ : 0);

    auto shareFence = [](Gpu& owner, Gpu& other, ComPtr<ID3D12Fence>& onOwner, ComPtr<ID3D12Fence>& onOther) {
        HR(owner.device->CreateFence(0, D3D12_FENCE_FLAG_SHARED | D3D12_FENCE_FLAG_SHARED_CROSS_ADAPTER,
                                     IID_PPV_ARGS(&onOwner)));
        HANDLE h = nullptr;
        HR(owner.device->CreateSharedHandle(onOwner.Get(), nullptr, GENERIC_ALL, nullptr, &h));
        const HRESULT result = other.device->OpenSharedHandle(h, IID_PPV_ARGS(&onOther));
        CloseHandle(h);
        check(result, "OpenSharedHandle(fence)");
    };
    shareFence(render_, aux_, outFence_, outFenceOnAux_);
    HR(render_.device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&drawFence_)));
    for (ID3D12Fence** f : {auxInFence_.GetAddressOf(), workFence_.GetAddressOf(), shownFence_.GetAddressOf()}) {
        HR(aux_.device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(f)));
    }
    outRing_.create(outFenceOnAux_.Get(), auxInFence_.Get());
    pairRing_.create(workFence_.Get(), shownFence_.Get());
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
    wc.lpszClassName = L"salida004";
    if (!RegisterClassW(&wc)) throw std::runtime_error("RegisterClass falló");
    window_ = CreateWindowExW(0, wc.lpszClassName, L"salida004", WS_POPUP, windowRect_.left, windowRect_.top,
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
    d.BufferCount = kBackbuffers;
    d.Scaling = DXGI_SCALING_STRETCH;
    d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    d.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    if (tearing_) d.Flags |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
    ComPtr<IDXGISwapChain1> sc;
    HR(factory_->CreateSwapChainForHwnd(presentQueue_.Get(), window_, &d, nullptr, nullptr, &sc));
    HR(factory_->MakeWindowAssociation(window_, DXGI_MWA_NO_ALT_ENTER));
    HR(sc.As(&swapchain_));
    HR(swapchain_->SetMaximumFrameLatency(1));
    latencyWaitable_ = swapchain_->GetFrameLatencyWaitableObject();
    if (!latencyWaitable_) throw std::runtime_error("la swapchain no dio objeto waitable");
    for (UINT i = 0; i < kBackbuffers; ++i) HR(swapchain_->GetBuffer(i, IID_PPV_ARGS(&backbuffers_[i])));
}

void App::createFrameResources() {
    ID3D12Device* rd = render_.device.Get();
    ID3D12Device* xd = aux_.device.Get();
    D3D12_DESCRIPTOR_HEAP_DESC hd{};
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    hd.NumDescriptors = kOut;
    HR(rd->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&rtvHeap_)));
    rtvStep_ = rd->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    for (UINT i = 0; i < kOut; ++i) {
        targets_[i] = makeLocalTexture(rd, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = rtvHeap_->GetCPUDescriptorHandleForHeapStart();
        rtv.ptr += static_cast<SIZE_T>(i) * rtvStep_;
        rd->CreateRenderTargetView(targets_[i].Get(), nullptr, rtv);
        drawCommands_[i].create(rd, D3D12_COMMAND_LIST_TYPE_DIRECT);
        outCommands_[i].create(rd, D3D12_COMMAND_LIST_TYPE_COPY);
    }
    for (UINT i = 0; i < kPairs; ++i) {
        auxTextures_[i] = makeLocalTexture(xd, D3D12_RESOURCE_FLAG_NONE);
        generated_[i] = makeLocalTexture(xd, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
        auxInCommands_[i].create(xd, D3D12_COMMAND_LIST_TYPE_COPY);
        workCommands_[i].create(xd, D3D12_COMMAND_LIST_TYPE_COMPUTE);
        for (UINT k = 0; k < 2; ++k) blitCommands_[i * 2 + k].create(xd, D3D12_COMMAND_LIST_TYPE_DIRECT);
    }
    renderData_.create(rd, kOut);
    auxData_.create(xd, kPairs);
    generatedImage_.create(xd, kPairs);
    for (UINT i = 0; i < kOut; ++i) {
        if (options_.extraData) {
            depth_[i] = makeLocalTexture(rd, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, DXGI_FORMAT_R32_FLOAT, dataWidth_, dataHeight_);
            motion_[i] = makeLocalTexture(rd, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, DXGI_FORMAT_R16G16_FLOAT, dataWidth_, dataHeight_);
        }
        renderData_.bind(rd, i, targets_[i].Get(), depth_[i].Get(), motion_[i].Get(), options_.extraData);
    }
    for (UINT i = 0; i < kPairs; ++i) {
        if (options_.extraData) {
            auxDepth_[i] = makeLocalTexture(xd, D3D12_RESOURCE_FLAG_NONE, DXGI_FORMAT_R32_FLOAT, dataWidth_, dataHeight_);
            auxMotion_[i] = makeLocalTexture(xd, D3D12_RESOURCE_FLAG_NONE, DXGI_FORMAT_R16G16_FLOAT, dataWidth_, dataHeight_);
        }
        generatedImage_.bind(xd, i, auxTextures_[i].Get(), generated_[i].Get());
        auxData_.bind(xd, i, auxTextures_[i].Get(), auxDepth_[i].Get(), auxMotion_[i].Get(), false);
    }
    drawTimer_.create(rd, render_.direct.Get(), kOut);
    prepareTimer_.create(rd, render_.direct.Get(), kOut);
    outTimer_.create(rd, render_.copyOut.Get(), kOut);
    auxInTimer_.create(xd, aux_.copyIn.Get(), kPairs);
    workTimer_.create(xd, aux_.compute.Get(), kPairs);
    workload_.create(aux_, options_.workMs, false, options_.workParts);
    gameLoad_.create(render_, options_.loadMs, true, options_.loadParts);
    blitTimer_.create(xd, presentQueue_.Get(), kPairs * 2);
    for (auto& f : blitFrames_) f = kNoFrame;
    digitRects_.reserve(20 * 7);

    // Reservado antes de empezar: sin asignaciones por frame. Sin --seconds, hasta una hora.
    const double seconds = options_.seconds > 0.0 ? options_.seconds + 5.0 : 3600.0;
    records_.resize(static_cast<size_t>(seconds * options_.fps) + 1);
    drawStartTicks_.resize(records_.size());
}

void App::calibrateWorkloads() {
    auto calibrate = [this](Workload& load, ID3D12Device* device, ID3D12CommandQueue* queue, Commands& commands,
                            GpuTimer& timer, double target, const char* name) {
        if (!load.enabled()) return;
        // Al menos un segundo, para que suban los relojes de la GPU.
        double measured = 0.0;
        bool done = false;
        const int64_t end = qpcNow() + qpcFrequency();
        for (int i = 0; !done; ++i) {
            done = i >= 60 && qpcNow() >= end;
            commands.begin();
            timer.start(commands.list.Get(), 0);
            load.record(commands.list.Get());
            timer.stop(commands.list.Get(), 0);
            commands.submit(queue);
            waitIdle(device, queue);
            measured = timer.readMs(0);
            if (!done) load.adjust(measured, 1.0);  // lo impreso es la carga que queda
        }
        std::printf("carga en la %s: pedida %.2f ms, queda en %.2f ms (%u iteraciones por dispatch)\n", name, target, measured,
                    load.iterationsPerDispatch());
    };
    calibrate(gameLoad_, render_.device.Get(), render_.direct.Get(), drawCommands_[0], drawTimer_, options_.loadMs,
              "principal");
    calibrate(workload_, aux_.device.Get(), aux_.compute.Get(), workCommands_[0], workTimer_, options_.workMs,
              "auxiliar");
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

    // La posición sale de la hora prevista del frame: un descarte se ve como un salto.
    const LONG x = barX(records_[frame].scheduledMs);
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
    // Por tandas: con 33 rectángulos (frame 28888) el driver de NVIDIA 32.0.16.2140 termina el proceso.
    constexpr size_t kBatch = 16;
    for (size_t i = 0; i < digitRects_.size(); i += kBatch) {
        const size_t n = std::min(kBatch, digitRects_.size() - i);
        list->ClearRenderTargetView(rtv, yellow, static_cast<UINT>(n), digitRects_.data() + i);
    }

    auto toCommon = transition(targets_[slot].Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COMMON);
    list->ResourceBarrier(1, &toCommon);
}

bool App::waitFence(ID3D12Fence* fence, UINT64 value, HANDLE event) {
    while (completed(fence) < value) {
        HR(fence->SetEventOnCompletion(value, event));
        const HANDLE handles[] = {stopEvent_, event};
        if (WaitForMultipleObjects(2, handles, FALSE, INFINITE) == WAIT_OBJECT_0) return false;
    }
    return true;
}

// Solo cuando outFence completó el slot.
void App::harvestOut(UINT slot, size_t frame) {
    if (!isDrawOnly(frame)) records_[frame].outRenderMs = outTimer_.readMs(slot);
    records_[frame].drawMs = drawTimer_.readMs(slot);
    records_[frame].prepareMs = prepareTimer_.readMs(slot);
    drawStartTicks_[frame] = drawTimer_.startTicks(slot);
    if (options_.verify) records_[frame].sent = renderData_.read(slot);
}

// Solo cuando workFence completó el slot: implica también la ida.
void App::harvestPair(UINT slot, size_t frame) {
    FrameRecord& r = records_[frame];
    r.outAuxMs = auxInTimer_.readMs(slot);
    if (options_.verify) {
        r.received = auxData_.read(slot);
        r.compared = true;
    }
    if (workload_.enabled()) {
        r.workMs = workTimer_.readMs(slot);
        workload_.adjust(r.workMs, 0.1);
    }
}

// Solo cuando shownFence liberó el slot (o con las colas vacías).
void App::harvestBlit(UINT slot) {
    const size_t frame = blitFrames_[slot].exchange(kNoFrame);
    if (frame == kNoFrame) return;
    FrameRecord& r = records_[frame];
    if (r.status == FrameStatus::Presented) r.blitGeneratedMs = blitTimer_.readMs(slot * 2);
    r.blitRealMs = blitTimer_.readMs(slot * 2 + 1);
}

// Duerme y gasta el último ms en espera activa. false si hay que parar.
bool App::waitUntil(HANDLE timer, int64_t deadline) {
    const int64_t spin = qpcFrequency() / 1000;
    const int64_t remaining = deadline - qpcNow();
    if (remaining > spin) {
        LARGE_INTEGER due;
        due.QuadPart = -((remaining - spin) * 10'000'000 / qpcFrequency());
        SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE);
        const HANDLE handles[] = {stopEvent_, timer};
        if (WaitForMultipleObjects(2, handles, FALSE, INFINITE) == WAIT_OBJECT_0) return false;
    }
    while (qpcNow() < deadline) YieldProcessor();
    return true;
}

// Hora prevista de un frame, en ms desde el inicio. Con --variar, el juego va irregular.
double App::schedule(size_t frame) const {
    const double noise = static_cast<double>((frame * 7919 + 13) % 101) / 100.0 - 0.5;  // repetible
    return std::max(0.0, (static_cast<double>(frame) + noise * options_.variation / 50.0) * 1000.0 / options_.fps);
}

// Hilo render. Su cola DIRECT no espera ningún fence: la ida sale por otra cola.
void App::produce() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    const HANDLE timer = makePreciseTimer();
    const double period = static_cast<double>(qpcFrequency()) / options_.fps;
    UINT64 seq = 0;

    for (size_t frame = 0; !stop_; ++frame) {
        if (frame >= records_.size()) {
            std::puts("registro lleno: se termina la corrida");
            requestStop();
            break;
        }
        records_[frame].scheduledMs = schedule(frame);
        const int64_t deadline = startQpc_ + msToTicks(records_[frame].scheduledMs);
        if (!waitUntil(timer, deadline)) break;

        const int64_t start = qpcNow();
        // Más de un periodo tarde: se salta el frame en vez de acumular atraso.
        const bool late = static_cast<double>(start - deadline) > period;
        const int acquired = late ? -1 : outRing_.acquire([this](UINT slot, size_t old) {
            harvestOut(slot, old);
            records_[old].status = isDrawOnly(old) ? FrameStatus::DrawOnly : FrameStatus::DroppedOut;
        });
        if (acquired < 0) {
            records_[frame].status = FrameStatus::Skipped;
            frameCount_ = frame + 1;
            continue;
        }
        const UINT i = static_cast<UINT>(acquired);
        ++seq;
        records_[frame].startAtMs = ticksToMs(start - startQpc_);

        Commands& draw = drawCommands_[i];
        draw.begin();
        drawTimer_.start(draw.list.Get(), i);
        gameLoad_.record(draw.list.Get());
        drawPattern(draw.list.Get(), i, frame);
        drawTimer_.stop(draw.list.Get(), i);
        // Se mide aparte del dibujo: un juego ya tiene estos datos.
        prepareTimer_.start(draw.list.Get(), i);
        if (options_.extraData) {
            renderData_.recordFill(draw.list.Get(), i, static_cast<UINT>(frame), depth_[i].Get(), motion_[i].Get(), dataWidth_, dataHeight_);
        }
        if (options_.verify) renderData_.recordSum(draw.list.Get(), i);
        prepareTimer_.stop(draw.list.Get(), i);
        draw.submit(render_.direct.Get());
        HR(render_.direct->Signal(drawFence_.Get(), seq));

        // En los tramos sin copias el frame solo se dibuja; outFence avanza igual y libera el slot.
        const bool drawOnly = isDrawOnly(frame);
        HR(render_.copyOut->Wait(drawFence_.Get(), seq));
        if (!drawOnly) {
            Commands& out = outCommands_[i];
            out.begin();
            outTimer_.start(out.list.Get(), i);
            out.list->CopyResource(outOnRender_[i].Get(), targets_[i].Get());
            if (options_.extraData) {
                if (!isFaulty(frame)) copyData(out.list.Get(), dataOnRender_[i].Get(), layout_.depth, depth_[i].Get(), true);
                copyData(out.list.Get(), dataOnRender_[i].Get(), layout_.motion, motion_[i].Get(), true);
            }
            outTimer_.stop(out.list.Get(), i);
            out.submit(render_.copyOut.Get());
        }
        HR(render_.copyOut->Signal(outFence_.Get(), seq));

        frameCount_ = frame + 1;
        outRing_.publish(i, seq, frame, drawOnly);
    }
    CloseHandle(timer);
}

// Hilo generador. Toma siempre el frame más nuevo y encadena en GPU el resto del
// recorrido. No empieza el frame N hasta que N-1 llegó a la auxiliar y N-2 terminó su
// carga: como mucho dos en vuelo, para no acumular cola.
void App::generate() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    const HANDLE fenceEvent = makeEvent(false);
    const HANDLE progress = makeEvent(false);
    double previousMs = 0.0;
    const auto dropPair = [this](UINT slot, size_t old) {
        harvestPair(slot, old);
        records_[old].status = FrameStatus::DroppedPair;
    };

    for (UINT64 seq = 1; !stop_; ++seq) {
        if (!waitFence(auxInFence_.Get(), seq - 1, fenceEvent)) return;
        if (seq > 2 && !waitFence(workFence_.Get(), seq - 2, fenceEvent)) return;

        // Primero el slot del par; el de ida se elige al final para que sea el más nuevo.
        int pair = -1;
        while ((pair = pairRing_.acquire(dropPair)) < 0) {
            pairRing_.notifyProgress(progress, true);
            const HANDLE handles[] = {stopEvent_, progress};
            if (WaitForMultipleObjects(2, handles, FALSE, INFINITE) == WAIT_OBJECT_0) return;
        }
        const UINT b = static_cast<UINT>(pair);
        harvestBlit(b);

        UINT a = 0;
        Slot in;
        while (!outRing_.takeNewest(seq, a, in, [this](UINT slot, size_t old) {
            harvestOut(slot, old);
            records_[old].status = FrameStatus::DroppedOut;
        })) {
            outRing_.notifyProgress(progress, false);
            const HANDLE handles[] = {stopEvent_, outRing_.published(), progress};
            if (WaitForMultipleObjects(3, handles, FALSE, INFINITE) == WAIT_OBJECT_0) return;
        }
        harvestOut(a, in.frame);

        // 1. Heap -> local de la auxiliar. auxInFence libera el slot de ida.
        Commands& auxIn = auxInCommands_[b];
        auxIn.begin();
        auxInTimer_.start(auxIn.list.Get(), b);
        auxIn.list->CopyResource(auxTextures_[b].Get(), outOnAux_[a].Get());
        if (options_.extraData) {
            copyData(auxIn.list.Get(), dataOnAux_[a].Get(), layout_.depth, auxDepth_[b].Get(), false);
            copyData(auxIn.list.Get(), dataOnAux_[a].Get(), layout_.motion, auxMotion_[b].Get(), false);
        }
        auxInTimer_.stop(auxIn.list.Get(), b);
        HR(aux_.copyIn->Wait(outFenceOnAux_.Get(), in.seq));
        auxIn.submit(aux_.copyIn.Get());
        HR(aux_.copyIn->Signal(auxInFence_.Get(), seq));

        // 2. Carga que imita a XeFG (vacía si no se pide) y frame a medio camino.
        const double realMs = records_[in.frame].scheduledMs;
        Commands& work = workCommands_[b];
        work.begin();
        if (options_.verify) auxData_.recordSum(work.list.Get(), b);
        workTimer_.start(work.list.Get(), b);
        workload_.record(work.list.Get());
        generatedImage_.record(work.list.Get(), b, generated_[b].Get(), static_cast<UINT>(barX(realMs)),
                               static_cast<UINT>(barX(0.5 * (previousMs + realMs))));
        workTimer_.stop(work.list.Get(), b);
        previousMs = realMs;
        HR(aux_.compute->Wait(auxInFence_.Get(), seq));
        work.submit(aux_.compute.Get());
        HR(aux_.compute->Signal(workFence_.Get(), seq));

        pairRing_.publish(b, seq, in.frame);
    }
}

// Hilo presentador. Toma el par más nuevo ya terminado y lo muestra cuando dice el pacer.
// El blit se envía antes de la hora: en ella solo falta Present. El slot es suyo hasta que
// shownFence pasa por el blit del real.
void App::present() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    const HANDLE progress = makeEvent(false);
    const HANDLE timer = makePreciseTimer();
    PacingPolicy pacing;
    int64_t lastPresent = 0;
    uint64_t lastSegment = 0;
    UINT64 clockGpu = 0, clockCpu = 0;

    // Copia una imagen al backbuffer y la presenta a su hora. Devuelve la hora del Present, 0 si hay que parar.
    const auto show = [&](ID3D12Resource* image, UINT index, double atMs, UINT64 release) -> int64_t {
        const HANDLE latency[] = {stopEvent_, latencyWaitable_};
        if (WaitForMultipleObjects(2, latency, FALSE, INFINITE) == WAIT_OBJECT_0) return 0;
        ID3D12Resource* target = backbuffers_[swapchain_->GetCurrentBackBufferIndex()].Get();
        Commands& blit = blitCommands_[index];
        blit.begin();
        blitTimer_.start(blit.list.Get(), index);
        const auto toCopy = transition(target, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_DEST);
        blit.list->ResourceBarrier(1, &toCopy);
        blit.list->CopyResource(target, image);
        const auto toPresent = transition(target, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PRESENT);
        blit.list->ResourceBarrier(1, &toPresent);
        blitTimer_.stop(blit.list.Get(), index);
        blit.submit(presentQueue_.Get());
        // Antes del Present: el slot se libera con el blit, no con la pantalla.
        if (release) HR(presentQueue_->Signal(shownFence_.Get(), release));
        if (!waitUntil(timer, startQpc_ + msToTicks(atMs))) return 0;
        const int64_t now = qpcNow();
        HR(swapchain_->Present(options_.vsync ? 1 : 0, tearing_ ? DXGI_PRESENT_ALLOW_TEARING : 0));
        return now;
    };

    for (UINT64 count = 1; !stop_; ++count) {
        UINT b = 0;
        Slot in;
        while (!pairRing_.takeNewest(count, b, in, [this](UINT slot, size_t old) {
            harvestPair(slot, old);
            records_[old].status = FrameStatus::DroppedPair;
        })) {
            pairRing_.notifyProgress(progress, false);
            const HANDLE handles[] = {stopEvent_, pairRing_.published(), progress};
            if (WaitForMultipleObjects(3, handles, FALSE, INFINITE) == WAIT_OBJECT_0) return;
        }
        harvestPair(b, in.frame);

        FrameRecord& r = records_[in.frame];
        r.takenAtMs = ticksToMs(qpcNow() - startQpc_);
        // Los relojes de GPU y CPU derivan: se vuelven a alinear cada segundo.
        if (count % 64 == 1) HR(aux_.compute->GetClockCalibration(&clockGpu, &clockCpu));
        const double sinceClock = static_cast<double>(static_cast<int64_t>(workTimer_.endTicks(b) - clockGpu)) * 1000.0 /
                                  static_cast<double>(workTimer_.frequency());
        r.readyAtMs = std::min(r.takenAtMs, ticksToMs(static_cast<int64_t>(clockCpu) - startQpc_) + sinceClock);
        // La entrada anterior ya la escribió el hilo render, antes de publicar este frame.
        const double before = in.frame ? records_[in.frame - 1].startAtMs : kNoData;
        const PacingPlan plan = pacing.plan(r.startAtMs, before == kNoData ? 0.0 : r.startAtMs - before, r.readyAtMs, r.takenAtMs);
        r.delayMs = pacing.delay();
        // Entre dos tramos hay una pausa a propósito: no es un intervalo.
        const uint64_t segment = segmentOf(in.frame);
        const bool continues = lastPresent && segment == lastSegment;
        lastSegment = segment;

        // El estado se fija antes del Signal que libera el slot: harvestBlit lo lee.
        r.status = plan.showGenerated ? FrameStatus::Presented : FrameStatus::RealOnly;
        blitFrames_[b] = in.frame;
        if (plan.showGenerated) {
            const int64_t at = show(generated_[b].Get(), b * 2, plan.generatedAt, 0);
            if (!at) {
                r.status = FrameStatus::NotPresented;
                blitFrames_[b] = kNoFrame;
                return;
            }
            r.generatedAtMs = ticksToMs(at - startQpc_);
            r.generatedLateMs = r.generatedAtMs - plan.generatedAt;
            if (continues) r.toGeneratedMs = ticksToMs(at - lastPresent);
            lastPresent = at;
        }
        const int64_t at = show(auxTextures_[b].Get(), b * 2 + 1, plan.realAt, count);
        if (!at) {
            r.status = FrameStatus::NotPresented;
            blitFrames_[b] = kNoFrame;
            return;
        }
        r.realAtMs = ticksToMs(at - startQpc_);
        r.realLateMs = r.realAtMs - plan.realAt;
        r.latencyMs = r.realAtMs - r.startAtMs;
        if (plan.showGenerated) r.toRealMs = ticksToMs(at - lastPresent);
        else if (continues) r.toGeneratedMs = ticksToMs(at - lastPresent);
        lastPresent = at;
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
    drainD3D12(render_, "principal", debugCounts_);
    drainD3D12(aux_, "auxiliar", debugCounts_);
    drainDxgi(dxgiInfo_.Get(), dxgiNext_, debugCounts_);
}

struct Column {
    const char* csv;
    const char* label;
    double FrameRecord::*field;
};
constexpr Column kColumns[] = {
    {"intervalo_dibujo_gpu_ms", "intervalo dibujo GPU", &FrameRecord::drawIntervalMs},
    {"dibujo_gpu_ms", "dibujo GPU", &FrameRecord::drawMs},
    {"preparacion_ms", "relleno de prueba", &FrameRecord::prepareMs},
    {"ida_principal_ms", "ida: principal", &FrameRecord::outRenderMs},
    {"ida_auxiliar_ms", "ida: auxiliar", &FrameRecord::outAuxMs},
    {"trabajo_ms", "trabajo en auxiliar", &FrameRecord::workMs},
    {"blit_generado_ms", "blit generado", &FrameRecord::blitGeneratedMs},
    {"blit_real_ms", "blit real", &FrameRecord::blitRealMs},
    {"inicio_ms", nullptr, &FrameRecord::startAtMs},
    {"listo_ms", nullptr, &FrameRecord::readyAtMs},
    {"tomado_ms", nullptr, &FrameRecord::takenAtMs},
    {"present_generado_ms", nullptr, &FrameRecord::generatedAtMs},
    {"present_real_ms", nullptr, &FrameRecord::realAtMs},
    {"retraso_pacer_ms", "retraso del pacer", &FrameRecord::delayMs},
    {"tarde_generado_ms", "generado, tarde", &FrameRecord::generatedLateMs},
    {"tarde_real_ms", "real, tarde", &FrameRecord::realLateMs},
    {"intervalo_a_generado_ms", "real -> generado", &FrameRecord::toGeneratedMs},
    {"intervalo_a_real_ms", "generado -> real", &FrameRecord::toRealMs},
    {"latencia_real_ms", "inicio -> real", &FrameRecord::latencyMs},
};

void App::writeCsv() const {
    FILE* f = csvFile_;
    std::fputs("frame,estado", f);
    for (const Column& c : kColumns) std::fprintf(f, ",%s", c.csv);
    std::fputs(",descartados_acumulados,saltados_acumulados\n", f);
    constexpr const char* names[] = {"sin_presentar", "presentado", "descartado_ida", "descartado_par", "saltado", "solo_dibujo", "solo_real"};
    uint64_t dropped = 0, skipped = 0;
    for (size_t i = 0; i < frameCount_; ++i) {
        const FrameRecord& r = records_[i];
        if (r.status == FrameStatus::DroppedOut || r.status == FrameStatus::DroppedPair) ++dropped;
        if (r.status == FrameStatus::Skipped) ++skipped;
        std::fprintf(f, "%zu,%s", i, names[static_cast<size_t>(r.status)]);
        for (const Column& c : kColumns) {
            if (r.*c.field == kNoData) std::fputc(',', f);
            else std::fprintf(f, ",%.4f", r.*c.field);
        }
        std::fprintf(f, ",%llu,%llu\n", static_cast<unsigned long long>(dropped),
                     static_cast<unsigned long long>(skipped));
    }
    const bool bad = std::ferror(f) != 0;
    if (std::fclose(f) != 0 || bad) throw std::runtime_error("error al escribir el CSV");
}

void App::printSummary() const {
    std::array<size_t, 7> counts{};
    for (size_t i = 0; i < frameCount_; ++i) ++counts[static_cast<size_t>(records_[i].status)];
    std::printf("\nframes %zu | con generado %zu | solo real %zu | descartados en ida %zu, en par %zu | saltados %zu | solo dibujo %zu | sin presentar %zu\n",
                frameCount_.load(), counts[1], counts[6], counts[2], counts[3], counts[4], counts[5], counts[0]);
    for (const Column& c : kColumns) {
        if (!c.label) continue;
        std::vector<double> v;
        for (size_t i = 0; i < frameCount_; ++i) {
            if (records_[i].*c.field != kNoData) v.push_back(records_[i].*c.field);
        }
        if (v.empty()) {
            std::printf("%-22s sin datos\n", c.label);
            continue;
        }
        std::sort(v.begin(), v.end());
        double sum = 0.0;
        for (double x : v) sum += x;
        auto percentile = [&](double p) { return v[static_cast<size_t>(p * static_cast<double>(v.size() - 1))]; };
        std::printf("%-22s prom %7.3f  p50 %7.3f  p99 %7.3f  p99.9 %7.3f  max %7.3f ms\n", c.label,
                    sum / static_cast<double>(v.size()), percentile(0.5), percentile(0.99), percentile(0.999), v.back());
    }
    if (options_.alternateSeconds > 0.0) {
        // Sin el primer medio segundo de cada tramo: aún hay trabajo del anterior.
        const auto settling = static_cast<size_t>(0.5 * options_.fps);
        for (const bool alone : {true, false}) {
            std::vector<double> v;
            size_t skipped = 0;
            for (size_t i = settling; i < frameCount_; ++i) {
                if (isDrawOnly(i) != alone || segmentOf(i - settling) != segmentOf(i)) continue;
                if (records_[i].status == FrameStatus::Skipped) ++skipped;
                if (records_[i].drawMs != kNoData) v.push_back(records_[i].drawMs);
            }
            if (v.empty()) continue;
            std::sort(v.begin(), v.end());
            std::printf("dibujo GPU %s ida: p50 %.3f  p99 %.3f ms (%zu dibujados, %zu saltados)\n",
                        alone ? "SIN" : "CON", v[v.size() / 2],
                        v[static_cast<size_t>(0.99 * static_cast<double>(v.size() - 1))], v.size(), skipped);
        }
    }
    if (options_.debug) {
        std::printf("capa de depuración: %llu errores, %llu avisos\n",
                    static_cast<unsigned long long>(debugCounts_.errors),
                    static_cast<unsigned long long>(debugCounts_.warnings));
    }
}

// Devuelve cuántos frames no cuadran con lo esperado (con --falla, los que se dañaron a propósito).
size_t App::verifyData() const {
    if (!options_.verify) return 0;
    size_t compared = 0, unexpected = 0, faults = 0, detected = 0;
    size_t empty = 0;
    Sums bad{};
    for (size_t i = 0; i < frameCount_; ++i) {
        const FrameRecord& r = records_[i];
        if (!r.compared) continue;
        ++compared;
        // El ruido nunca suma 0: un 0 delata que no se leyó nada.
        if (options_.extraData) empty += !r.sent[1] || !r.sent[2];
        for (size_t k = 0; k < bad.size(); ++k) bad[k] += r.sent[k] != r.received[k];
        if (isFaulty(i)) {
            ++faults;
            detected += r.sent[1] != r.received[1] && r.sent[0] == r.received[0] && r.sent[2] == r.received[2];
        } else {
            unexpected += r.sent != r.received;
        }
    }
    std::printf("verificación: %zu frames comparados | distintos: color %u", compared, bad[0]);
    if (options_.extraData) std::printf(", profundidad %u, vectores %u\n", bad[1], bad[2]);
    else std::puts(" (profundidad y vectores: no enviados)");
    std::puts("  la verificación alarga la latencia: estos tiempos no valen como medición");
    if (options_.fault) std::printf("  dañados a propósito %zu, detectados %zu\n", faults, detected);
    const bool proved = compared && !empty && (faults || !options_.fault);
    if (!proved) std::puts("  ERROR: la prueba no comparó lo que debía");
    return unexpected + (faults - detected) + (proved ? 0 : 1);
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
        calibrateWorkloads();
    });
    if (failed_) {
        drainMessages();
        return 1;
    }
    std::printf("%.3f fps base, VSync %s, tearing %s. Esc para salir.\n", options_.fps, options_.vsync ? "sí" : "no",
                tearing_ ? "sí" : "no");
    ShowWindow(window_, SW_SHOW);
    SetForegroundWindow(window_);

    startQpc_ = qpcNow() + qpcFrequency() / 10;
    std::thread presenter([this] { guarded("present", [this] { present(); }); });
    std::thread generator([this] { guarded("generador", [this] { generate(); }); });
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
    generator.join();
    presenter.join();

    // En el orden del recorrido: cada cola espera fences de la anterior.
    guarded("cierre", [&] {
        waitIdle(render_.device.Get(), render_.direct.Get());
        waitIdle(render_.device.Get(), render_.copyOut.Get());
        waitIdle(aux_.device.Get(), aux_.copyIn.Get());
        waitIdle(aux_.device.Get(), aux_.compute.Get());
        waitIdle(aux_.device.Get(), presentQueue_.Get());
        for (UINT i = 0; i < kPairs; ++i) harvestBlit(i);
    });
    // Contra el último frame dibujado: así un atasco con frames saltados también se ve.
    UINT64 lastTicks = 0;
    for (size_t i = 0; i < frameCount_; ++i) {
        const UINT64 ticks = drawStartTicks_[i];
        if (!ticks) continue;
        if (lastTicks && ticks > lastTicks) records_[i].drawIntervalMs = drawTimer_.toMs(ticks - lastTicks);
        lastTicks = ticks;
    }
    drainMessages();
    printSummary();
    const size_t mismatches = verifyData();
    writeCsv();
    std::printf("CSV: %ls\n", options_.csv.c_str());
    std::fflush(stdout);
    return failed_ || debugCounts_.errors || mismatches ? 1 : 0;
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
