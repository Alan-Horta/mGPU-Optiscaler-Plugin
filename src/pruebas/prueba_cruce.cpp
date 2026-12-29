// Comprueba bit a bit que el color, la profundidad y los vectores llegan intactos a la GPU que
// presenta, y mide cuánto cuestan los dos últimos. Usa las dos GPUs; no necesita OptiScaler.
#include "adapters/d3d12_cross_adapter/frame_transport.h"
#include "common/handle.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>

namespace {

constexpr UINT kWidth = 3440, kHeight = 1440;
constexpr std::size_t kSlots = 3;

using Pixels = std::vector<UINT>;  // todo lo que se prueba ocupa 4 bytes por pixel

Pixels noise(ImageSize s, UINT seed) {
    Pixels p(std::size_t{s.width} * s.height);
    UINT x = seed * 2654435761u + 1;
    for (UINT& v : p) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        v = x;
    }
    return p;
}

// Sube o baja imágenes completas y espera a que termine.
class Copier {
public:
    Copier(ID3D12Device* device, ID3D12CommandQueue* queue) : device_(device), queue_(queue) { commands_.create(device, D3D12_COMMAND_LIST_TYPE_DIRECT); }

    void write(ID3D12Resource* texture, const Pixels& pixels, ImageSize size, D3D12_RESOURCE_STATES state) {
        const auto [buffer, pitch] = staging(size, D3D12_HEAP_TYPE_UPLOAD);
        BYTE* data = nullptr;
        HR(buffer->Map(0, nullptr, reinterpret_cast<void**>(&data)));
        for (UINT y = 0; y < size.height; ++y) std::memcpy(data + std::size_t{y} * pitch, &pixels[std::size_t{y} * size.width], size.width * 4u);
        buffer->Unmap(0, nullptr);
        copy(texture, buffer.Get(), size, pitch, state, true);
    }
    Pixels read(ID3D12Resource* texture, ImageSize size, D3D12_RESOURCE_STATES state) {
        const auto [buffer, pitch] = staging(size, D3D12_HEAP_TYPE_READBACK);
        copy(texture, buffer.Get(), size, pitch, state, false);
        Pixels pixels(std::size_t{size.width} * size.height);
        BYTE* data = nullptr;
        HR(buffer->Map(0, nullptr, reinterpret_cast<void**>(&data)));
        for (UINT y = 0; y < size.height; ++y) std::memcpy(&pixels[std::size_t{y} * size.width], data + std::size_t{y} * pitch, size.width * 4u);
        buffer->Unmap(0, nullptr);
        return pixels;
    }

private:
    std::pair<ComPtr<ID3D12Resource>, UINT> staging(ImageSize size, D3D12_HEAP_TYPE type) {
        const UINT pitch = (size.width * 4 + 255) / 256 * 256;
        D3D12_RESOURCE_DESC d{};
        d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        d.Width = UINT64{pitch} * size.height;
        d.Height = d.DepthOrArraySize = d.MipLevels = 1;
        d.SampleDesc.Count = 1;
        d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = type;
        ComPtr<ID3D12Resource> buffer;
        HR(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d,
                                            type == D3D12_HEAP_TYPE_UPLOAD ? D3D12_RESOURCE_STATE_GENERIC_READ : D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                            IID_PPV_ARGS(&buffer)));
        return {buffer, pitch};
    }
    void copy(ID3D12Resource* texture, ID3D12Resource* buffer, ImageSize size, UINT pitch, D3D12_RESOURCE_STATES state, bool upload) {
        const auto wanted = upload ? D3D12_RESOURCE_STATE_COPY_DEST : D3D12_RESOURCE_STATE_COPY_SOURCE;
        const D3D12_TEXTURE_COPY_LOCATION image{texture, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
        D3D12_TEXTURE_COPY_LOCATION memory{buffer, D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, {}};
        memory.PlacedFootprint.Footprint = {texture->GetDesc().Format, size.width, size.height, 1, pitch};
        const D3D12_BOX box{0, 0, 0, size.width, size.height, 1};
        commands_.begin();
        const auto in = transition(texture, state, wanted), out = transition(texture, wanted, state);
        if (state != wanted) commands_.list->ResourceBarrier(1, &in);
        if (upload) commands_.list->CopyTextureRegion(&image, 0, 0, 0, &memory, &box);
        else commands_.list->CopyTextureRegion(&memory, 0, 0, 0, &image, &box);
        if (state != wanted) commands_.list->ResourceBarrier(1, &out);
        commands_.submit(queue_);
        drainQueue(device_, queue_, "prueba");
    }
    ID3D12Device* const device_;
    ID3D12CommandQueue* const queue_;
    Commands commands_;
};

struct Bench {
    Bench() {
        HR(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)));
        ComPtr<IDXGIAdapter1> adapter;
        ComPtr<ID3D12Device> device;
        for (UINT i = 0; !device && factory->EnumAdapters1(i, &adapter) == S_OK; ++i) {
            DXGI_ADAPTER_DESC1 d{};
            HR(adapter->GetDesc1(&d));
            if (d.VendorId == 0x10DE) HR(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device)));
        }
        if (!device) throw std::runtime_error("no hay GPU NVIDIA para el juego");
        const D3D12_COMMAND_QUEUE_DESC qd{};
        HR(device->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue)));
        game = std::make_unique<GameQueue>(queue.Get());
        window = CreateWindowExW(0, L"STATIC", L"prueba_cruce", WS_POPUP, 0, 0, 64, 64, nullptr, nullptr, nullptr, nullptr);
        DXGI_SWAP_CHAIN_DESC1 d{};
        d.Width = kWidth;
        d.Height = kHeight;
        d.Format = DXGI_FORMAT_R10G10B10A2_UNORM;
        d.SampleDesc.Count = 1;
        d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        d.BufferCount = 3;
        d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        output = std::make_unique<SecondGpuOutput>(factory.Get(), device->GetAdapterLuid(), window, d, nullptr);
        color = createTexture(device.Get(), d.Format, kWidth, kHeight, D3D12_RESOURCE_STATE_COMMON);
        inputs.reset({kWidth, kHeight});
        transport = std::make_unique<FrameTransport>(*game, *output, std::vector{color.Get()}, inputs, kSlots);
        onGame = std::make_unique<Copier>(device.Get(), queue.Get());
        onOutput = std::make_unique<Copier>(output->device(), output->queue());
        list.create(device.Get(), D3D12_COMMAND_LIST_TYPE_DIRECT);
    }
    ~Bench() {
        transport.reset();
        output.reset();
        DestroyWindow(window);
    }

    void capture(ID3D12Resource* depth, ID3D12Resource* motion, D3D12_RESOURCE_STATES state) {
        const InputTextures t{list.list.Get(), depth, motion, state, state};
        if (!inputs.accept(game->device(), t)) throw std::runtime_error("no aceptó los datos");
        if (const UINT64 busy = inputs.busyUntil()) transport->holdGameUntilSent(busy);
        list.begin();
        inputs.record(t);
        list.submit(queue.Get());
    }
    // Como FramePipeline, sin hilos: aquí cada frame termina antes del siguiente.
    void cross() {
        ++seq;
        game->markDrawn(seq);
        const FramePacket packet{0, inputs.take()};
        transport->send(seq % kSlots, packet, seq);
        if (packet.inputs) inputs.markSent(seq);
        const Handle arrived = makeEvent(false);
        transport->notifyWhenArrived(seq, arrived.get());
        if (WaitForSingleObject(arrived.get(), 5000) != WAIT_OBJECT_0) throw std::runtime_error("no llegó");
        arrivedAt = std::chrono::steady_clock::now();
        transport->receive(seq % kSlots, seq);
        output->drain();
    }

    ComPtr<IDXGIFactory4> factory;
    ComPtr<ID3D12CommandQueue> queue;
    std::unique_ptr<GameQueue> game;
    HWND window = nullptr;
    std::unique_ptr<SecondGpuOutput> output;
    ComPtr<ID3D12Resource> color;
    GameInputs inputs;
    std::unique_ptr<FrameTransport> transport;
    std::unique_ptr<Copier> onGame, onOutput;
    Commands list;
    UINT64 seq = 0;
    std::chrono::steady_clock::time_point arrivedAt;
};

bool sameImages(Bench& b) {
    struct Case {
        ImageSize size;
        DXGI_FORMAT depth, motion;
        D3D12_RESOURCE_STATES state;
    };
    // Tamaños de Requiem y otros, como con resolución dinámica; formatos y estados que puede dar un juego.
    const Case cases[] = {
        {{1720, 720}, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R16G16_FLOAT, D3D12_RESOURCE_STATE_COPY_DEST},
        {{1721, 719}, DXGI_FORMAT_R32_TYPELESS, DXGI_FORMAT_R16G16_TYPELESS, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE},
        {{860, 360}, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R16G16_FLOAT, D3D12_RESOURCE_STATE_COMMON},
        {{3440, 1440}, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R16G16_FLOAT, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE},
        {{1720, 720}, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R16G16_FLOAT, D3D12_RESOURCE_STATE_COPY_SOURCE},
    };
    bool ok = true;
    UINT seed = 0;
    for (int round = 0; round < 2; ++round) {
        for (const Case& c : cases) {
            const auto depth = createTexture(b.game->device(), c.depth, c.size.width, c.size.height, c.state);
            const auto motion = createTexture(b.game->device(), c.motion, c.size.width, c.size.height, c.state);
            const Pixels color = noise({kWidth, kHeight}, ++seed), z = noise(c.size, ++seed), v = noise(c.size, ++seed);
            b.onGame->write(b.color.Get(), color, {kWidth, kHeight}, D3D12_RESOURCE_STATE_COMMON);
            b.onGame->write(depth.Get(), z, c.size, c.state);
            b.onGame->write(motion.Get(), v, c.size, c.state);
            b.capture(depth.Get(), motion.Get(), c.state);
            // Lo que haga el juego después con sus texturas no debe notarse.
            b.onGame->write(depth.Get(), v, c.size, c.state);
            b.onGame->write(motion.Get(), z, c.size, c.state);
            b.cross();
            const bool goodColor = b.onOutput->read(b.output->backbuffer(), {kWidth, kHeight}, D3D12_RESOURCE_STATE_PRESENT) == color;
            const bool goodDepth = b.onOutput->read(b.transport->depth(), c.size, D3D12_RESOURCE_STATE_COPY_DEST) == z;
            const bool goodMotion = b.onOutput->read(b.transport->motion(), c.size, D3D12_RESOURCE_STATE_COPY_DEST) == v;
            std::printf("%4ux%-4u  color %s, profundidad %s, vectores %s\n", c.size.width, c.size.height, goodColor ? "igual" : "DISTINTO",
                        goodDepth ? "igual" : "DISTINTA", goodMotion ? "iguales" : "DISTINTOS");
            ok = ok && goodColor && goodDepth && goodMotion;
        }
    }
    return ok;
}

void measure(Bench& b, bool withInputs) {
    const ImageSize size{1720, 720};
    const auto depth = createTexture(b.game->device(), GameInputs::kDepthFormat, size.width, size.height, D3D12_RESOURCE_STATE_COMMON);
    const auto motion = createTexture(b.game->device(), GameInputs::kMotionFormat, size.width, size.height, D3D12_RESOURCE_STATE_COMMON);
    std::vector<double> out, in;
    for (int i = 0; i < 400; ++i) {
        if (withInputs) b.capture(depth.Get(), motion.Get(), D3D12_RESOURCE_STATE_COMMON);
        b.game->drain();  // solo el cruce, sin la espera al juego
        const auto start = std::chrono::steady_clock::now();
        b.cross();
        const auto end = std::chrono::steady_clock::now();
        if (i < 100) continue;  // sube el reloj de las GPUs
        out.push_back(std::chrono::duration<double, std::milli>(b.arrivedAt - start).count());
        in.push_back(std::chrono::duration<double, std::milli>(end - b.arrivedAt).count());
    }
    const auto median = [](std::vector<double>& v) {
        std::sort(v.begin(), v.end());
        return v[v.size() / 2];
    };
    const double a = median(out), c = median(in);
    std::printf("%-26s salir de la 3080 %.2f ms, leerlo en la 6600 %.2f ms, total %.2f ms\n", withInputs ? "color + datos 1720x720:" : "solo color:", a, c, a + c);
}

}  // namespace

int main() {
    SetConsoleOutputCP(CP_UTF8);
    try {
        Bench b;
        const bool ok = sameImages(b);
        for (const bool withInputs : {false, true, false, true}) measure(b, withInputs);
        std::printf(ok ? "todo bien\n" : "FALLÓ\n");
        return ok ? 0 : 1;
    } catch (const std::exception& e) {
        std::printf("ERROR: %s\n", e.what());
        return 1;
    }
}
