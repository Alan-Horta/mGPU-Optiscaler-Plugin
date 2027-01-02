// ¿Se puede presentar parejo desde la GPU del juego mientras el juego la carga? Sin plugin ni segunda GPU: la imagen sale de
// la memoria del sistema, como llegaría de la otra. Un hilo hace de juego, sin presentar; el principal presenta a ritmo fijo.
// regreso.exe <modo> <ms de carga> <fps del juego> <fps en pantalla> <segundos> [debug] [csv=archivo] [olas] [antes=ms]
//   copia    el viaje por la cola de copias y una copia corta a la salida, al llegar
//   directa  todo en la cola de la salida, al llegar
//   junto    como copia, pero la copia corta va pegada al Present
//   espera   como copia, con el Present enviado antes: la GPU lo suelta a su hora, con un fence
//   sabe     como copia, y adelanta el Present si el juego está usando la GPU (lo sabe porque es el mismo programa)
//   predice  como sabe, y calcula con el frame anterior cuándo empieza y termina el juego
//   mide     lo mismo que sabe, pero lo averigua: si la copia corta tarda, la GPU está ocupada. Sirve con cualquier juego
// csv: hora de cada Present y de cada frame del juego, para compararlas con PresentMon.
#include "common/clock.h"
#include "pruebas/carga_shader.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <thread>
#include <vector>

extern "C" __declspec(dllexport) DWORD NvOptimusEnablement = 1;

namespace {
constexpr UINT kW = 3440, kH = 1440, kBuffers = 3;

struct Lane {  // una cola con sus listas y su fence
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocators[kBuffers];
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12Fence> fence;
    UINT64 value = 0;
    void create(ID3D12Device* d, D3D12_COMMAND_LIST_TYPE type, int priority) {
        D3D12_COMMAND_QUEUE_DESC qd{type, priority};
        HR(d->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue)));
        for (auto& a : allocators) HR(d->CreateCommandAllocator(type, IID_PPV_ARGS(&a)));
        HR(d->CreateCommandList(0, type, allocators[0].Get(), nullptr, IID_PPV_ARGS(&list)));
        HR(list->Close());
        HR(d->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)));
    }
    void begin() {  // espera a que quede libre la lista de hace kBuffers vueltas
        if (value >= kBuffers) HR(fence->SetEventOnCompletion(value - kBuffers + 1, nullptr));
        auto& a = allocators[value % kBuffers];
        HR(a->Reset());
        HR(list->Reset(a.Get(), nullptr));
    }
    UINT64 send() {
        HR(list->Close());
        ID3D12CommandList* lists[] = {list.Get()};
        queue->ExecuteCommandLists(1, lists);
        HR(queue->Signal(fence.Get(), ++value));
        return value;
    }
    void idle() { HR(fence->SetEventOnCompletion(value, nullptr)); }
};

ComPtr<ID3D12Resource> texture(ID3D12Device* d, bool written) {
    D3D12_RESOURCE_DESC t{};
    t.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    t.Width = kW, t.Height = kH, t.DepthOrArraySize = t.MipLevels = 1, t.SampleDesc.Count = 1;
    t.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
    t.Flags = written ? D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS : D3D12_RESOURCE_FLAG_NONE;
    const D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_DEFAULT};
    ComPtr<ID3D12Resource> r;
    HR(d->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &t, written ? D3D12_RESOURCE_STATE_UNORDERED_ACCESS : D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&r)));
    return r;
}

double median(std::vector<double> v) {
    if (v.empty()) return 0;
    std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
    return v[v.size() / 2];
}
}  // namespace

int main(int argc, char** argv) try {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 6) return std::printf("regreso <copia|directa> <ms> <fps juego> <fps pantalla> <s> [debug]\n"), 2;
    const std::string mode = argv[1];
    const bool copyQueue = mode != "directa", together = mode == "junto", gated = mode == "espera", knows = mode == "sabe", probes = mode == "mide", predicts = mode == "predice";
    constexpr double kBusyLead = 2.3, kFreeLead = 0.4, kProbeAt = 3.2, kProbeBusy = 0.5;  // ms; medidos en la RTX 3080
    bool debug = false, waves = false;
    int priority = D3D12_COMMAND_QUEUE_PRIORITY_HIGH;  // de la cola de la salida
    double phase = 0;  // cuánto después de la primera imagen empieza el juego
    double lead = 0;  // cuánto antes de su hora se presenta
    std::string csv;
    for (int i = 6; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "debug") debug = true;
        else if (a == "olas") waves = true;
        else if (a == "normal") priority = D3D12_COMMAND_QUEUE_PRIORITY_NORMAL;
        else if (a.starts_with("fase=")) phase = atof(a.c_str() + 5);
        else if (a.starts_with("csv=")) csv = a.substr(4);
        else if (a.starts_with("antes=")) lead = atof(a.c_str() + 6);
        else throw std::runtime_error("no conozco " + a);
    }
    const double loadMs = atof(argv[2]), gameEvery = 1000 / atof(argv[3]), showEvery = 1000 / atof(argv[4]), seconds = atof(argv[5]);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (debug) {
        ComPtr<ID3D12Debug> layer;
        HR(D3D12GetDebugInterface(IID_PPV_ARGS(&layer)));
        layer->EnableDebugLayer();
    }
    ComPtr<IDXGIFactory6> factory;
    HR(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)));
    ComPtr<IDXGIAdapter1> adapter;
    ComPtr<ID3D12Device> device;
    for (UINT i = 0; !device && factory->EnumAdapters1(i, &adapter) == S_OK; ++i) {
        DXGI_ADAPTER_DESC1 d{};
        HR(adapter->GetDesc1(&d));
        if (d.VendorId == 0x10DE) HR(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device)));
    }
    if (!device) throw std::runtime_error("no hay GPU NVIDIA");

    WNDCLASSW wc{};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"regreso033";
    RegisterClassW(&wc);
    const HWND window = CreateWindowExW(0, wc.lpszClassName, L"regreso033", WS_POPUP | WS_VISIBLE, 0, 0, kW, kH, nullptr, nullptr, wc.hInstance, nullptr);

    Lane game, sender, show;
    game.create(device.Get(), D3D12_COMMAND_LIST_TYPE_DIRECT, D3D12_COMMAND_QUEUE_PRIORITY_NORMAL);
    sender.create(device.Get(), D3D12_COMMAND_LIST_TYPE_COPY, D3D12_COMMAND_QUEUE_PRIORITY_HIGH);
    show.create(device.Get(), D3D12_COMMAND_LIST_TYPE_DIRECT, priority);  // la de la swapchain

    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.Width = kW, sd.Height = kH, sd.Format = DXGI_FORMAT_R10G10B10A2_UNORM, sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT, sd.BufferCount = kBuffers, sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING | DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    ComPtr<IDXGISwapChain1> created;
    ComPtr<IDXGISwapChain3> swapchain;
    HR(factory->CreateSwapChainForHwnd(show.queue.Get(), window, &sd, nullptr, nullptr, &created));
    HR(created.As(&swapchain));
    HR(swapchain->SetMaximumFrameLatency(1));
    const Handle turn(swapchain->GetFrameLatencyWaitableObject());

    // Dos imágenes lisas y casi iguales: lo que se mide es el ritmo.
    const UINT64 pitch = (kW * 4 + 255) & ~255ull;
    D3D12_RESOURCE_DESC bd{D3D12_RESOURCE_DIMENSION_BUFFER, 0, pitch * kH, 1, 1, 1, DXGI_FORMAT_UNKNOWN, {1, 0}, D3D12_TEXTURE_LAYOUT_ROW_MAJOR, D3D12_RESOURCE_FLAG_NONE};
    const D3D12_HEAP_PROPERTIES upload{D3D12_HEAP_TYPE_UPLOAD};
    ComPtr<ID3D12Resource> images[2];
    for (int i = 0; i < 2; ++i) {
        HR(device->CreateCommittedResource(&upload, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&images[i])));
        UINT* p = nullptr;
        HR(images[i]->Map(0, nullptr, reinterpret_cast<void**>(&p)));
        std::fill(p, p + pitch * kH / 4, 0xC0000000u | (100u + 8 * i) << 20 | 90u << 10 | 60u);
        images[i]->Unmap(0, nullptr);
    }

    const auto source = [&](ID3D12Resource* image) {
        D3D12_TEXTURE_COPY_LOCATION l{image, D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};
        l.PlacedFootprint = {0, {sd.Format, kW, kH, 1, static_cast<UINT>(pitch)}};
        return l;
    };
    ComPtr<ID3D12Resource> middles[kBuffers];
    for (auto& m : middles) {
        D3D12_RESOURCE_DESC t{};
        t.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        t.Width = kW, t.Height = kH, t.DepthOrArraySize = t.MipLevels = 1, t.SampleDesc.Count = 1, t.Format = sd.Format;
        const D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_DEFAULT};
        HR(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &t, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&m)));
    }

    const auto from = texture(device.Get(), false), to = texture(device.Get(), true);
    ShaderLoad load;
    load.pieces = 20;
    load.create(device.Get(), from.Get(), to.Get());
    double one = 0;
    for (int i = 0; i < 20; ++i) {
        const double start = nowMs();
        game.begin();
        load.record(game.list.Get(), 200);
        game.send();
        game.idle();
        one = (nowMs() - start) / 200;
    }
    const UINT passes = static_cast<UINT>(loadMs / one);

    std::atomic<bool> stop = false, playing = false;
    std::atomic<double> started = 0, lasted = 0, period = 0;  // del juego, en ms
    std::vector<double> gameTimes, gameStarts;
    gameTimes.reserve(1 << 14);
    gameStarts.reserve(1 << 14);
    const double begin = nowMs() + 50;
    std::jthread player([&] {
        const PreciseTimer timer;
        double next = begin + phase;
        while (!stop) {
            timer.waitUntil(next, nullptr);
            const double start = nowMs();
            next = std::max(next + (waves ? gameEvery / (1 + 0.25 * std::sin(start * 6.2832 / 4000)) : gameEvery), start);
            gameStarts.push_back(start);
            game.begin();
            load.record(game.list.Get(), passes);
            if (started > 0) period = nowMs() - started;
            started = nowMs();
            playing = true;
            game.send();
            game.idle();
            playing = false;
            lasted = nowMs() - started;
            gameTimes.push_back(nowMs() - start);
        }
    });

    const struct Stopper {  // también si algo falla: sin esto el hilo no terminaría
        std::atomic<bool>& flag;
        ~Stopper() { flag = true; }
    } stopper{stop};
    const PreciseTimer timer;
    std::vector<double> copyTimes, presents, probeTimes;
    ComPtr<ID3D12Fence> gate;  // modo espera: la CPU lo señala a la hora de cada imagen
    HR(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&gate)));
    UINT64 lateCopies = 0, shown = 0;
    for (double at = begin; at < begin + seconds * 1000; at += showEvery, ++shown) {
        for (MSG m; PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) DispatchMessageW(&m);
        timer.waitUntil(at - 6.2, nullptr);  // la imagen llega 6.2 ms antes de su hora, como de la otra GPU
        WaitForSingleObject(turn.get(), 100);
        ComPtr<ID3D12Resource> target;
        HR(swapchain->GetBuffer(swapchain->GetCurrentBackBufferIndex(), IID_PPV_ARGS(&target)));
        const double sent = nowMs();
        // El viaje desde la memoria del sistema, a una textura propia de esta GPU.
        ID3D12Resource* const middle = middles[shown % kBuffers].Get();
        if (copyQueue) {
            sender.begin();
            D3D12_TEXTURE_COPY_LOCATION dst{middle, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
            dst.SubresourceIndex = 0;
            const auto src = source(images[shown % 2].Get());
            sender.list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
            const UINT64 arrived = sender.send();
            HR(show.queue->Wait(sender.fence.Get(), arrived));
        }
        // En la salida solo puede escribir la cola de la swapchain.
        show.begin();
        const auto in = transition(target.Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_DEST), out = transition(target.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PRESENT);
        show.list->ResourceBarrier(1, &in);
        if (copyQueue) {
            show.list->CopyResource(target.Get(), middle);
        } else {
            D3D12_TEXTURE_COPY_LOCATION dst{target.Get(), D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
            dst.SubresourceIndex = 0;
            const auto src = source(images[shown % 2].Get());
            show.list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        }
        show.list->ResourceBarrier(1, &out);
        if (together) {
            sender.idle();
            timer.waitUntil(at - lead, nullptr);
            show.send();
        } else if (probes) {
            sender.idle();
            timer.waitUntil(at - kProbeAt, nullptr);
            const double start = nowMs();
            show.send();
            show.idle();
            const double took = nowMs() - start;
            probeTimes.push_back(took);
            lead = took > kProbeBusy ? kBusyLead : kFreeLead;
        } else {
            show.send();
            show.idle();
        }
        if (predicts) {
            timer.waitUntil(at - kBusyLead, nullptr);
            // Ocupada: sale a los kBusyLead, o al terminar el juego si termina antes. Libre: casi al momento.
            const double free = at - kFreeLead, end = started + lasted, next = started + period;
            lead = playing && end > free ? kBusyLead : kFreeLead;
            // El siguiente empieza en medio: presentar justo antes sale temprano, y justo después, tarde. Lo que quede más cerca.
            if (const double until = at - next; lead == kFreeLead && until > kFreeLead && until < kBusyLead) {
                const double before = until + 0.15, after = until - 0.15;
                lead = before - kFreeLead < kBusyLead - after ? before : after;
            }
        }
        if (knows) {
            timer.waitUntil(at - kBusyLead, nullptr);
            lead = playing ? kBusyLead : kFreeLead;
            while (!playing && nowMs() < at - kFreeLead) YieldProcessor();
            if (playing) lead = kBusyLead;  // empezó en la espera: sale ya
        }
        copyTimes.push_back(nowMs() - sent);
        if (!together && nowMs() > at) ++lateCopies;
        if (gated) HR(show.queue->Wait(gate.Get(), shown + 1));
        else timer.waitUntil(at - lead, nullptr);
        presents.push_back(nowMs());
        if (const HRESULT hr = swapchain->Present(0, DXGI_PRESENT_ALLOW_TEARING); FAILED(hr)) {
            std::printf("frame %llu, motivo 0x%08lX\n", shown, static_cast<unsigned long>(device->GetDeviceRemovedReason()));
            reportErrors(device.Get(), "GPU del juego");
            HR(hr);
        }
        if (gated) {
            timer.waitUntil(at - lead, nullptr);
            presents.back() = nowMs();
            HR(gate->Signal(shown + 1));
        }
    }
    stop = true;
    player.join();
    if (!csv.empty()) {
        std::FILE* f = nullptr;
        if (fopen_s(&f, csv.c_str(), "w")) throw std::runtime_error("no se pudo escribir " + csv);
        for (std::size_t i = 0; i < presents.size(); ++i) std::fprintf(f, "p,%.4f,%.4f\n", presents[i], begin + showEvery * static_cast<double>(i));
        for (std::size_t i = 0; i < gameTimes.size(); ++i) std::fprintf(f, "j,%.4f,%.4f\n", gameStarts[i], gameTimes[i]);
        std::fclose(f);
    }
    std::vector<double> sorted = copyTimes;
    std::sort(sorted.begin(), sorted.end());
    std::printf("%s: carga %.1f ms (%u pasadas de %.3f), juego %.0f fps y %.2f ms por frame | copia mediana %.2f p99 %.2f | tarde %llu de %llu\n", argv[1], loadMs, passes, one,
                gameTimes.size() / seconds, median(gameTimes), median(copyTimes), sorted[sorted.size() * 99 / 100], lateCopies, shown);
    if (probes) {
        std::sort(probeTimes.begin(), probeTimes.end());
        std::printf("copia corta:");
        for (const int q : {1, 10, 25, 50, 75, 90, 99}) std::printf(" p%d %.2f", q, probeTimes[probeTimes.size() * q / 100]);
        std::printf("\n");
    }
    show.begin();
    show.send();  // vacía lo presentado antes de soltar la swapchain
    show.idle();
    if (debug) reportErrors(device.Get(), "GPU del juego");
    return 0;
} catch (const std::exception& e) {
    std::printf("ERROR: %s\n", e.what());
    return 1;
}
