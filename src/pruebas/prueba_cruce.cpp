// Comprueba bit a bit que el color, la profundidad y los vectores llegan intactos a la GPU que
// presenta, y mide cuánto cuestan los dos últimos. Usa las dos GPUs; no necesita OptiScaler.
#include "adapters/d3d12/data_formats.h"
#include "adapters/d3d12_cross_adapter/frame_transport.h"
#include "adapters/d3d12_cross_adapter/return_stage.h"
#include "common/handle.h"

#include <d3d12sdklayers.h>
#include <dxgi1_6.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>

namespace {

constexpr UINT kWidth = 3440, kHeight = 1440;
constexpr std::size_t kSlots = 3;

using Pixels = std::vector<BYTE>;

Pixels noise(ImageSize s, UINT seed, UINT pixelBytes = 4) {
    Pixels p(std::size_t{s.width} * s.height * pixelBytes);
    UINT x = seed * 2654435761u + 1;
    for (std::size_t i = 0; i < p.size(); i += 2) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        std::memcpy(&p[i], &x, 2);
    }
    return p;
}

// Con stencil se lee y escribe solo el plano de la profundidad.
DXGI_FORMAT planeFormat(DXGI_FORMAT f) {
    if (f == DXGI_FORMAT_D16_UNORM) return DXGI_FORMAT_R16_TYPELESS;
    return f == DXGI_FORMAT_R32G8X24_TYPELESS || f == DXGI_FORMAT_D32_FLOAT_S8X24_UINT || f == DXGI_FORMAT_D32_FLOAT ? DXGI_FORMAT_R32_TYPELESS : f;
}
UINT pixelBytes(DXGI_FORMAT f) {
    if (const auto z = depthFormatOf(f)) return bytesPerPixel(dxgiOf(*z));
    if (const auto v = motionFormatOf(f)) return bytesPerPixel(dxgiOf(*v));
    return 4;
}

// Sube o baja imágenes, o su esquina de ese tamaño, y espera a que termine.
class Copier {
public:
    Copier(ID3D12Device* device, ID3D12CommandQueue* queue) : device_(device), queue_(queue) { commands_.create(device, D3D12_COMMAND_LIST_TYPE_DIRECT); }

    void write(ID3D12Resource* texture, const Pixels& pixels, ImageSize size, D3D12_RESOURCE_STATES state) {
        const std::size_t row = std::size_t{size.width} * pixelBytes(texture->GetDesc().Format);
        const auto [buffer, pitch] = staging(row, size.height, D3D12_HEAP_TYPE_UPLOAD);
        BYTE* data = nullptr;
        HR(buffer->Map(0, nullptr, reinterpret_cast<void**>(&data)));
        for (UINT y = 0; y < size.height; ++y) std::memcpy(data + std::size_t{y} * pitch, &pixels[y * row], row);
        buffer->Unmap(0, nullptr);
        copy(texture, buffer.Get(), size, pitch, state, true);
    }
    Pixels read(ID3D12Resource* texture, ImageSize size, D3D12_RESOURCE_STATES state) {
        const std::size_t row = std::size_t{size.width} * pixelBytes(texture->GetDesc().Format);
        const auto [buffer, pitch] = staging(row, size.height, D3D12_HEAP_TYPE_READBACK);
        copy(texture, buffer.Get(), size, pitch, state, false);
        Pixels pixels(row * size.height);
        BYTE* data = nullptr;
        HR(buffer->Map(0, nullptr, reinterpret_cast<void**>(&data)));
        for (UINT y = 0; y < size.height; ++y) std::memcpy(&pixels[y * row], data + std::size_t{y} * pitch, row);
        buffer->Unmap(0, nullptr);
        return pixels;
    }

private:
    std::pair<ComPtr<ID3D12Resource>, UINT> staging(std::size_t row, UINT height, D3D12_HEAP_TYPE type) {
        const UINT pitch = static_cast<UINT>((row + 255) / 256 * 256);
        D3D12_RESOURCE_DESC d{};
        d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        d.Width = UINT64{pitch} * height;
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
        memory.PlacedFootprint.Footprint = {planeFormat(texture->GetDesc().Format), size.width, size.height, 1, pitch};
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
        for (UINT i = 0; factory->EnumAdapters1(i, &adapter) == S_OK; ++i) {
            DXGI_ADAPTER_DESC1 d{};
            HR(adapter->GetDesc1(&d));
            auto& found = d.VendorId == 0x10DE ? device : output;
            if (!found && (d.VendorId == 0x10DE || d.VendorId == 0x1002)) HR(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&found)));
        }
        if (!device || !output) throw std::runtime_error("hacen falta una GPU NVIDIA y una AMD");
        const D3D12_COMMAND_QUEUE_DESC qd{};
        HR(device->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue)));
        game = std::make_unique<D3D12GameQueue>(queue.Get());
        copier.emplace(device.Get());
        inputs.emplace(*copier);
        constexpr DXGI_FORMAT kFormat = DXGI_FORMAT_R10G10B10A2_UNORM;
        frames = std::make_shared<OutputFrames>(output.Get(), kFormat, ImageSize{kWidth, kHeight}, 1);
        HR(output->CreateCommandQueue(&qd, IID_PPV_ARGS(&outputQueue)));
        color = createTexture(device.Get(), kFormat, kWidth, kHeight, D3D12_RESOURCE_STATE_COMMON);
        inputs->reset({kWidth, kHeight}, kFormat);
        transport = std::make_unique<FrameTransport>(*game, frames, std::vector{color.Get()}, *inputs, kSlots);
        onGame = std::make_unique<Copier>(device.Get(), queue.Get());
        onOutput = std::make_unique<Copier>(output.Get(), outputQueue.Get());
        list.create(device.Get(), D3D12_COMMAND_LIST_TYPE_DIRECT);
    }
    ~Bench() { transport->drain(); }

    // hudless solo cuenta si separateUi.
    void capture(ID3D12Resource* depth, ID3D12Resource* motion, D3D12_RESOURCE_STATES state, bool separateUi = false, ID3D12Resource* hudless = nullptr, ImageSize render = {}) {
        InputTextures t;
        t.list = list.list.Get();
        t.depth = D3D12InputCopier::describe(depth, state);
        t.motion = D3D12InputCopier::describe(motion, state);
        t.hudless = D3D12InputCopier::describe(hudless, state);
        t.render = render;
        t.values.separateUi = separateUi;
        if (!inputs->accept(t)) throw std::runtime_error("no aceptó los datos");
        if (const UINT64 busy = inputs->busyUntil()) transport->holdGameUntilSent(busy);
        list.begin();
        inputs->record(t);
        list.submit(queue.Get());
    }
    // Como FramePipeline, sin hilos: aquí cada frame termina antes del siguiente.
    void cross() {
        ++seq;
        game->markDrawn(seq);
        const FramePacket packet{0, inputs->take()};
        transport->send(seq % kSlots, packet, seq);
        if (packet.inputs) inputs->markSent(seq);
        const Handle arrived = makeEvent(false);
        transport->notifyWhenArrived(seq, arrived.get());
        if (WaitForSingleObject(arrived.get(), 5000) != WAIT_OBJECT_0) throw std::runtime_error("no llegó");
        arrivedAt = std::chrono::steady_clock::now();
        transport->receive(seq % kSlots, seq, 0, seq);
        HR(frames->received()->SetEventOnCompletion(seq, nullptr));
    }

    ComPtr<IDXGIFactory4> factory;
    ComPtr<ID3D12CommandQueue> queue;
    std::unique_ptr<GameQueue> game;
    ComPtr<ID3D12Device> output;
    ComPtr<ID3D12CommandQueue> outputQueue;
    std::shared_ptr<OutputFrames> frames;
    ComPtr<ID3D12Resource> color;
    std::optional<D3D12InputCopier> copier;
    std::optional<GameInputs> inputs;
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
        D3D12_RESOURCE_FLAGS flags = D3D12_RESOURCE_FLAG_NONE;  // de la profundidad
        ImageSize texture = {};                                 // si es más grande que los datos: van en su esquina
    };
    // Tamaños de Requiem y otros, como con resolución dinámica; formatos y estados que puede dar un juego.
    const Case cases[] = {
        {{1720, 720}, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R16G16_FLOAT, D3D12_RESOURCE_STATE_COPY_DEST},
        {{1721, 719}, DXGI_FORMAT_R32_TYPELESS, DXGI_FORMAT_R16G16_TYPELESS, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE},
        {{860, 360}, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R16G16_FLOAT, D3D12_RESOURCE_STATE_COMMON},
        {{3440, 1440}, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R16G16_FLOAT, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE},
        {{1720, 720}, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R16G16_FLOAT, D3D12_RESOURCE_STATE_COPY_SOURCE},
        {{1720, 720}, DXGI_FORMAT_R32G8X24_TYPELESS, DXGI_FORMAT_R16G16_FLOAT, D3D12_RESOURCE_STATE_COPY_DEST},
        {{1720, 720}, DXGI_FORMAT_R32G8X24_TYPELESS, DXGI_FORMAT_R16G16_FLOAT, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL},
        {{1720, 720}, DXGI_FORMAT_D32_FLOAT_S8X24_UINT, DXGI_FORMAT_R16G16_FLOAT, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL},
        {{1720, 720}, DXGI_FORMAT_D32_FLOAT, DXGI_FORMAT_R16G16_FLOAT, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL},
        // FFXVI
        {{1720, 720}, DXGI_FORMAT_R16_FLOAT, DXGI_FORMAT_R16G16_FLOAT, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_FLAG_NONE, {3440, 1440}},
        {{1721, 719}, DXGI_FORMAT_R16_FLOAT, DXGI_FORMAT_R16G16_FLOAT, D3D12_RESOURCE_STATE_COMMON},
        {{1147, 481}, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R16G16_FLOAT, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_FLAG_NONE, {3440, 1440}},
        {{1720, 720}, DXGI_FORMAT_R16_TYPELESS, DXGI_FORMAT_R32G32_FLOAT, D3D12_RESOURCE_STATE_COMMON},
        {{1720, 720}, DXGI_FORMAT_D16_UNORM, DXGI_FORMAT_R16G16_FLOAT, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL},
        {{1720, 720}, DXGI_FORMAT_R16_UNORM, DXGI_FORMAT_R16G16B16A16_FLOAT, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE},
        {{1720, 720}, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R16G16B16A16_TYPELESS, D3D12_RESOURCE_STATE_COPY_SOURCE},
    };
    bool ok = true;
    UINT seed = 0;
    for (int round = 0; round < 2; ++round) {
        for (const Case& c : cases) {
            const ImageSize texture = c.texture.width ? c.texture : c.size;
            const auto depth = createTexture(b.game->device(), c.depth, texture.width, texture.height, c.state, c.flags);
            const auto motion = createTexture(b.game->device(), c.motion, texture.width, texture.height, c.state);
            const Pixels color = noise({kWidth, kHeight}, ++seed), z = noise(c.size, ++seed, pixelBytes(c.depth)), v = noise(c.size, ++seed, pixelBytes(c.motion));
            b.onGame->write(b.color.Get(), color, {kWidth, kHeight}, D3D12_RESOURCE_STATE_COMMON);
            b.onGame->write(depth.Get(), z, c.size, c.state);
            b.onGame->write(motion.Get(), v, c.size, c.state);
            b.capture(depth.Get(), motion.Get(), c.state, false, nullptr, c.size);
            // Lo que haga el juego después con sus texturas no debe notarse.
            b.onGame->write(depth.Get(), noise(c.size, seed + 500, pixelBytes(c.depth)), c.size, c.state);
            b.onGame->write(motion.Get(), noise(c.size, seed + 501, pixelBytes(c.motion)), c.size, c.state);
            b.cross();
            const FrameImages& got = (*b.frames)[0];
            const bool goodColor = b.onOutput->read(got.real.Get(), {kWidth, kHeight}, D3D12_RESOURCE_STATE_COMMON) == color;
            const bool goodDepth = b.onOutput->read(got.depth.Get(), c.size, D3D12_RESOURCE_STATE_COMMON) == z;
            const bool goodMotion = b.onOutput->read(got.motion.Get(), c.size, D3D12_RESOURCE_STATE_COMMON) == v;
            std::printf("%4ux%-4u de %4ux%-4u  formatos %2d y %2d  color %s, profundidad %s, vectores %s\n", c.size.width, c.size.height, texture.width,
                        texture.height, c.depth, c.motion, goodColor ? "igual" : "DISTINTO",
                        goodDepth ? "igual" : "DISTINTA", goodMotion ? "iguales" : "DISTINTOS");
            ok = ok && goodColor && goodDepth && goodMotion;
        }
    }
    return ok;
}

// Con la imagen sin interfaz: llega igual; si falta o no sirve, en su lugar llega el color.
bool sameHudless(Bench& b) {
    constexpr ImageSize kScreen{kWidth, kHeight}, kData{1720, 720};
    constexpr auto kState = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    ID3D12Device* const device = b.game->device();
    const auto depth = createTexture(device, DXGI_FORMAT_R32_FLOAT, kData.width, kData.height, kState);
    const auto motion = createTexture(device, DXGI_FORMAT_R16G16_FLOAT, kData.width, kData.height, kState);
    const auto typed = createTexture(device, DXGI_FORMAT_R10G10B10A2_UNORM, kWidth, kHeight, kState);
    const auto typeless = createTexture(device, DXGI_FORMAT_R10G10B10A2_TYPELESS, kWidth, kHeight, kState);
    const auto half = createTexture(device, DXGI_FORMAT_R10G10B10A2_UNORM, 1720, 720, kState);
    const auto other = createTexture(device, DXGI_FORMAT_R8G8B8A8_UNORM, kWidth, kHeight, kState);
    struct Case {
        const char* name;
        ID3D12Resource* image;
        bool used;
    };
    const Case cases[] = {{"de otro tamaño al empezar", half.Get(), false}, {"normal", typed.Get(), true}, {"sin tipo", typeless.Get(), true}, {"falta", nullptr, false},
                          {"normal otra vez", typed.Get(), true}, {"de otro tamaño", half.Get(), false}, {"de otro formato", other.Get(), false},
                          {"normal al final", typed.Get(), true}, {"y otra", typed.Get(), true}, {"y otra más", typed.Get(), true}};
    bool ok = true;
    UINT seed = 1000;
    for (const Case& c : cases) {
        const Pixels color = noise(kScreen, ++seed), bare = noise(kScreen, ++seed), z = noise(kData, ++seed), v = noise(kData, ++seed);
        b.onGame->write(b.color.Get(), color, kScreen, D3D12_RESOURCE_STATE_COMMON);
        b.onGame->write(depth.Get(), z, kData, kState);
        b.onGame->write(motion.Get(), v, kData, kState);
        if (c.used) b.onGame->write(c.image, bare, kScreen, kState);
        b.capture(depth.Get(), motion.Get(), kState, true, c.image);
        if (c.used) b.onGame->write(c.image, color, kScreen, kState);  // después ya no debe notarse
        b.cross();
        const FrameImages& got = (*b.frames)[0];
        const bool good = got.hudless && b.onOutput->read(got.hudless.Get(), kScreen, D3D12_RESOURCE_STATE_COMMON) == (c.used ? bare : color) &&
                          b.onOutput->read(got.real.Get(), kScreen, D3D12_RESOURCE_STATE_COMMON) == color &&
                          b.onOutput->read(got.depth.Get(), kData, D3D12_RESOURCE_STATE_COMMON) == z &&
                          b.onOutput->read(got.motion.Get(), kData, D3D12_RESOURCE_STATE_COMMON) == v;
        std::printf("%s  imagen sin interfaz, %s: %s\n", good ? "bien" : "MAL ", c.name, c.used ? "llega igual" : "llega el color");
        ok = ok && good;
    }
    return ok;
}

void measure(Bench& b, bool withInputs, bool withHudless = false, ImageSize size = {1720, 720}) {
    const auto depth = createTexture(b.game->device(), DXGI_FORMAT_R32_FLOAT, size.width, size.height, D3D12_RESOURCE_STATE_COMMON);
    const auto motion = createTexture(b.game->device(), DXGI_FORMAT_R16G16_FLOAT, size.width, size.height, D3D12_RESOURCE_STATE_COMMON);
    const auto hudless = createTexture(b.game->device(), DXGI_FORMAT_R10G10B10A2_UNORM, kWidth, kHeight, D3D12_RESOURCE_STATE_COMMON);
    std::vector<double> out, in;
    for (int i = 0; i < 400; ++i) {
        if (withInputs) b.capture(depth.Get(), motion.Get(), D3D12_RESOURCE_STATE_COMMON, withHudless, hudless.Get());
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
    const std::string data = "color + datos " + std::to_string(size.width) + "x" + std::to_string(size.height) + ":";
    std::printf("%-26s se puede leer a los %.2f ms, leerlo en la 6600 %.2f ms, total %.2f ms\n", withHudless ? "y la imagen sin interfaz:" : withInputs ? data.c_str() : "solo color:", a, c, a + c);
}

UINT64 errors(ID3D12Device* device) {
    ComPtr<ID3D12InfoQueue> info;
    HR(device->QueryInterface(IID_PPV_ARGS(&info)));
    UINT64 bad = 0;
    for (UINT64 i = 0; i < info->GetNumStoredMessages(); ++i) {
        SIZE_T size = 0;
        info->GetMessage(i, nullptr, &size);
        std::vector<char> bytes(size);
        auto* m = reinterpret_cast<D3D12_MESSAGE*>(bytes.data());
        if (FAILED(info->GetMessage(i, m, &size)) || m->Severity > D3D12_MESSAGE_SEVERITY_ERROR) continue;
        ++bad;
        std::printf("%s\n", m->pDescription);
    }
    std::printf("capa de depuración: %llu errores\n", bad);
    return bad;
}

// Hace como que genera: las imágenes ya están puestas. Señala cada una en la cola de la GPU que genera.
class ReadyMade final : public Generator {
public:
    ReadyMade(std::shared_ptr<OutputFrames> frames, ID3D12CommandQueue* queue) : frames_(std::move(frames)), queue_(queue) {}
    Generation prepare(std::size_t, const FrameInputs* inputs, bool, Generation wanted, std::uint64_t value) override {
        const Generation made = inputs ? wanted : Generation{};
        for (unsigned i = 1; i < made.count; ++i) HR(queue_->Signal(frames_->ready(), OutputFrames::signalOf(value, i)));
        HR(queue_->Signal(frames_->ready(), OutputFrames::lastSignalOf(value)));
        return made;
    }
    std::uint64_t received() const override { return 0; }
    std::uint64_t ready() const override { return 0; }
    std::uint64_t finished() const override { return 0; }
    bool isReady(std::uint64_t, unsigned) const override { return false; }
    void notifyWhenReady(std::uint64_t, unsigned, HANDLE) override {}
    void notifyWhenFinished(std::uint64_t, HANDLE) override {}
    double workMs(std::size_t) const override { return 0; }
    void drain() override { drainQueue(frames_->device(), queue_, "generador de prueba"); }

private:
    const std::shared_ptr<OutputFrames> frames_;
    ID3D12CommandQueue* const queue_;
};

// Se pierde la GPU que genera con un regreso a medias: las consultas avisan, vaciar termina pronto y la del juego sigue sana.
// Solo afecta a este proceso.
bool survivesLoss(Bench& b) {
    constexpr ImageSize kScreen{kWidth, kHeight};
    const auto made = std::make_shared<OutputFrames>(b.output.Get(), DXGI_FORMAT_R10G10B10A2_UNORM, kScreen, 1);
    const auto back = std::make_shared<OutputFrames>(b.game->device(), DXGI_FORMAT_R10G10B10A2_UNORM, kScreen, 1);
    ReturnStage stage(std::make_unique<ReadyMade>(made, b.outputQueue.Get()), made, back, 1);
    made->prepareGenerated(0, 2);
    ComPtr<ID3D12Fence> never;  // lo que genera no termina nunca
    HR(b.output->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&never)));
    HR(b.outputQueue->Wait(never.Get(), 1));
    const FrameInputs inputs;
    stage.prepare(0, &inputs, true, {2}, 1);
    bool ok = stage.finished() == 0;
    ComPtr<ID3D12Device5> device;
    HR(b.output.As(&device));
    device->RemoveDevice();
    const auto throws = [](auto&& f) {
        try {
            f();
        } catch (const std::exception& e) {
            std::printf("  avisa: %s\n", e.what());
            return true;
        }
        return false;
    };
    const bool noticed = throws([&] { stage.finished(); });
    const auto start = std::chrono::steady_clock::now();
    const bool drained = throws([&] { stage.drain(); });
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    const bool freed = back->ready()->GetCompletedValue() == OutputFrames::lastSignalOf(1), healthy = b.game->device()->GetDeviceRemovedReason() == S_OK;
    std::printf("se nota: %d, vaciar avisa: %d en %.0f ms, la cola del juego terminó: %d, su GPU sigue sana: %d\n", noticed, drained, ms, freed, healthy);
    return ok && noticed && drained && ms < 1000 && freed && healthy;
}

// Con el monitor en la GPU del juego: los generados vuelven iguales, cambiando de multiplicador y sin generar, y el real
// llega igual a las dos GPUs.
bool sameReturned(Bench& b) {
    constexpr std::size_t kFrames = 3;
    constexpr ImageSize kScreen{kWidth, kHeight};
    const auto made = std::make_shared<OutputFrames>(b.output.Get(), DXGI_FORMAT_R10G10B10A2_UNORM, kScreen, kFrames);
    const auto back = std::make_shared<OutputFrames>(b.game->device(), DXGI_FORMAT_R10G10B10A2_UNORM, kScreen, kFrames);
    ReturnStage stage(std::make_unique<ReadyMade>(made, b.outputQueue.Get()), made, back, kFrames);
    const Handle done = makeEvent(false);
    const auto wait = [&](const char* what) {
        if (WaitForSingleObject(done.get(), 5000) != WAIT_OBJECT_0) throw std::runtime_error(what);
    };
    bool ok = true;
    UINT seed = 5000;
    std::uint64_t value = 0;
    for (const unsigned count : {1u, 1u, 0u, 5u, 5u, 2u, 0u, 0u, 3u, 1u, 4u}) {
        const std::size_t frame = ++value % kFrames;
        made->prepareGenerated(frame, count);
        std::vector<Pixels> images;
        for (unsigned i = 0; i < count; ++i) {
            images.push_back(noise(kScreen, ++seed));
            b.onOutput->write((*made)[frame].generated[i].Get(), images.back(), kScreen, D3D12_RESOURCE_STATE_COMMON);
        }
        const FrameInputs inputs;
        const Generation got = stage.prepare(frame, count ? &inputs : nullptr, true, {std::max(count, 1u)}, value);
        stage.notifyWhenFinished(value, done.get());
        wait("no regresó");
        bool same = got.count == count && stage.ready() == value && stage.finished() == value;
        for (unsigned i = 0; i < count; ++i) {
            same = same && stage.isReady(value, i + 1) && b.onGame->read((*back)[frame].generated[i].Get(), kScreen, D3D12_RESOURCE_STATE_COMMON) == images[i];
        }
        std::printf("regreso de %u: %s\n", count, same ? "iguales" : "DISTINTOS");
        ok = ok && same;
    }
    stage.drain();

    for (std::uint64_t i = 1; i <= 5; ++i) {
        // Su espera al dibujo usa el número del juego: cada transporte sigue donde va la cuenta.
        const std::uint64_t seq = ++b.seq;
        const Pixels color = noise(kScreen, ++seed);
        b.onGame->write(b.color.Get(), color, kScreen, D3D12_RESOURCE_STATE_COMMON);
        b.game->markDrawn(seq);
        FrameTransport both(*b.game, made, {b.color.Get()}, *b.inputs, kSlots, back);
        both.send(seq % kSlots, {0, std::nullopt}, seq);
        both.notifyWhenArrived(seq, done.get());
        wait("no llegó");
        const std::uint64_t at = b.frames->received()->GetCompletedValue() + seq;  // siempre crece
        both.receive(seq % kSlots, seq, i % kFrames, at);
        both.drain();
        const bool same = both.released() == at && b.onGame->read((*back)[i % kFrames].real.Get(), kScreen, D3D12_RESOURCE_STATE_COMMON) == color &&
                          b.onOutput->read((*made)[i % kFrames].real.Get(), kScreen, D3D12_RESOURCE_STATE_COMMON) == color;
        std::printf("real en las dos GPUs: %s\n", same ? "igual" : "DISTINTO");
        ok = ok && same;
    }
    return ok;
}

}  // namespace

// Con --debug solo comprueba, con la capa de depuración. Con --tamanos solo mide con los datos de cada calidad de DLSS.
int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);
    try {
        const bool debug = argc > 1 && !std::strcmp(argv[1], "--debug");
        if (ComPtr<ID3D12Debug> layer; debug && SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&layer)))) layer->EnableDebugLayer();
        Bench b;
        if (argc > 1 && !std::strcmp(argv[1], "--tamanos")) {
            for (int round = 0; round < 2; ++round) {
                for (const ImageSize size : {ImageSize{1720, 720}, ImageSize{2293, 960}, ImageSize{2646, 1107}, ImageSize{3440, 1440}}) measure(b, true, false, size);
            }
            return 0;
        }
        if (argc > 1 && !std::strcmp(argv[1], "--perdida")) {
            const bool good = survivesLoss(b);
            std::printf(good ? "todo bien\n" : "FALLÓ\n");
            std::fflush(stdout);
            std::_Exit(good ? 0 : 1);  // la otra GPU ya no sirve en este proceso: no hay cierre normal
        }
        bool ok = sameImages(b);
        ok = sameHudless(b) && ok;
        ok = sameReturned(b) && ok;
        if (debug) {
            ok = !errors(b.game->device()) && !errors(b.output.Get()) && ok;
        } else {
            for (const bool withInputs : {false, true, false, true}) measure(b, withInputs);
            for (int i = 0; i < 2; ++i) measure(b, true, true);
        }
        std::printf(ok ? "todo bien\n" : "FALLÓ\n");
        return ok ? 0 : 1;
    } catch (const std::exception& e) {
        std::printf("ERROR: %s\n", e.what());
        return 1;
    }
}
