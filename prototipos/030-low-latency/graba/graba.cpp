// Copia desechable del plugin: con F8 guarda 24 frames seguidos tal como llegan a la segunda GPU, y cuándo dio el juego cada cámara.
// Genera con XeFG, igual que el normal. Los frames son del juego: no se suben a ningún lado.
#include "adapters/xefg/xefg_interpolator.h"
#include "common/clock.h"
#include "common/log.h"
#include "plugin/generation_inputs.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace {
namespace fs = std::filesystem;
constexpr std::size_t kFrames = 24;

// Lo que dio el juego en cada frame y cuándo. Lo escribe el hilo del juego.
struct Given { double ms; FrameInputs in; bool hudless; };
std::mutex givenMutex;
std::deque<Given> given;

void write(FILE* f, const FrameInputs& i) {
    std::fprintf(f, "%.6g,%.6g,%.6g,%.6g,%.6g,%.6g,%.6g,%d,%d,%d,%d,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g\n", i.motionScaleX, i.motionScaleY, i.jitterX, i.jitterY,
                 i.cameraNear, i.cameraFar, i.cameraFov, i.depthInverted, i.motionJittered, i.separateUi, i.hudless, i.position.x, i.position.y, i.position.z, i.up.x, i.up.y, i.up.z,
                 i.right.x, i.right.y, i.right.z, i.forward.x, i.forward.y, i.forward.z);
}
constexpr const char* kColumns = "escalaX,escalaY,jitterX,jitterY,cerca,lejos,fov,invertida,vectoresConJitter,separaInterfaz,sinInterfaz,posX,posY,posZ,arribaX,arribaY,arribaZ,derX,derY,derZ,frenteX,frenteY,frenteZ\n";

void beep(int times) { std::thread([times] { for (int i = 0; i < times; ++i) Beep(880, 120), Sleep(80); }).detach(); }

class Recorder final : public Interpolator {
public:
    explicit Recorder(ID3D12Device* device) : device_(device), inner_(createXefg(device)) {
        if (const char* at = std::getenv("GRABA_EN")) at_ = std::atoi(at);
        logLine("version que graba: F8 guarda %zu frames en la carpeta grabaciones, junto al plugin", kFrames);
    }
    ~Recorder() override { if (work_.joinable()) work_.join(); }

    void record(ID3D12GraphicsCommandList* list, const FrameImages& i, const FrameInputs& in, bool follows, unsigned index, Generation what) override {
        inner_->record(list, i, in, follows, index, what);
        if (index + 1 != what.count) return;
        ++frame_;
        const bool down = (GetAsyncKeyState(VK_F8) & 0x8000) != 0, pressed = (down && !down_) || (at_ && frame_ == at_);
        down_ = down;
        if (state_ == State::Idle && pressed) start(i);
        else if (state_ == State::Ready) capture(list, i, in, follows, what);
        // La GPU ya terminó con las copias: hay como mucho dos frames en camino.
        else if (state_ == State::Waiting && --wait_ == 0) save();
    }
    bool canGoAhead() const override { return inner_->canGoAhead(); }
    bool succeeded() const override { return inner_->succeeded(); }

private:
    enum class State { Idle, Allocating, Ready, Waiting, Saving };
    struct Copy { ComPtr<ID3D12Resource> buffer; D3D12_PLACED_SUBRESOURCE_FOOTPRINT at{}; };
    struct Shot { Copy real, depth, motion, hudless; FrameInputs in; bool follows = false, withHudless = false; double ms = 0; Generation what; };

    ComPtr<ID3D12Resource> buffer(const D3D12_RESOURCE_DESC& d, D3D12_PLACED_SUBRESOURCE_FOOTPRINT& at) {
        UINT64 size = 0;
        device_->GetCopyableFootprints(&d, 0, 1, 0, &at, nullptr, nullptr, &size);
        D3D12_RESOURCE_DESC b{};
        b.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        b.Width = size, b.Height = b.DepthOrArraySize = b.MipLevels = 1;
        b.SampleDesc.Count = 1, b.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        D3D12_HEAP_PROPERTIES h{};
        h.Type = D3D12_HEAP_TYPE_READBACK;
        ComPtr<ID3D12Resource> r;
        HR(device_->CreateCommittedResource(&h, D3D12_HEAP_FLAG_NONE, &b, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&r)));
        return r;
    }
    // En otro hilo: pedir 1.2 GB tarda.
    void start(const FrameImages& i) {
        const D3D12_RESOURCE_DESC real = i.real->GetDesc(), depth = i.depth->GetDesc(), motion = i.motion->GetDesc();
        const bool hudless = i.hudless != nullptr;
        if (work_.joinable()) work_.join();
        state_ = State::Allocating;
        work_ = std::thread([=, this] {
            try {
                std::error_code e;
                wchar_t self[32768]{};
                GetModuleFileNameW(reinterpret_cast<HMODULE>(&__ImageBase), self, 32768);
                const fs::path base = fs::path(self).parent_path() / L"grabaciones";
                for (int n = 1; n < 100; ++n) if (folder_ = base / std::to_wstring(n); !fs::exists(folder_, e)) break;
                fs::create_directories(folder_, e);
                if (fs::space(folder_, e).available < 3ull << 30 || e) throw std::runtime_error("falta espacio en el disco (3 GB) o permiso para escribir");
                shots_.resize(kFrames);
                for (Shot& s : shots_) {
                    s.real.buffer = buffer(real, s.real.at), s.depth.buffer = buffer(depth, s.depth.at), s.motion.buffer = buffer(motion, s.motion.at);
                    if (hudless) s.hudless.buffer = buffer(real, s.hudless.at);
                }
                taken_ = 0;
                beep(1);
                state_ = State::Ready;
            } catch (const std::exception& e) {
                logLine("no se puede grabar: %s", e.what());
                shots_.clear();
                state_ = State::Idle;
            }
        });
    }
    void copy(ID3D12GraphicsCommandList* list, ID3D12Resource* from, const Copy& to) {
        const bool shared = (from->GetDesc().Flags & D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS) != 0;
        const auto in = transition(from, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_SOURCE), out = transition(from, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_COMMON);
        if (!shared) list->ResourceBarrier(1, &in);
        D3D12_TEXTURE_COPY_LOCATION d{to.buffer.Get(), D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, {}};
        d.PlacedFootprint = to.at;
        const D3D12_TEXTURE_COPY_LOCATION s{from, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
        list->CopyTextureRegion(&d, 0, 0, 0, &s, nullptr);
        if (!shared) list->ResourceBarrier(1, &out);
    }
    static bool same(ID3D12Resource* r, const Copy& c) {
        const auto d = r->GetDesc();
        return d.Width == c.at.Footprint.Width && d.Height == c.at.Footprint.Height;
    }
    void capture(ID3D12GraphicsCommandList* list, const FrameImages& i, const FrameInputs& in, bool follows, Generation what) {
        Shot& s = shots_[taken_];
        if (same(i.real.Get(), s.real) && same(i.depth.Get(), s.depth) && same(i.motion.Get(), s.motion)) {
            copy(list, i.real.Get(), s.real), copy(list, i.depth.Get(), s.depth), copy(list, i.motion.Get(), s.motion);
            s.withHudless = i.hudless && s.hudless.buffer;
            if (s.withHudless) copy(list, i.hudless.Get(), s.hudless);
            s.in = in, s.follows = follows, s.ms = nowMs(), s.what = what;
            ++taken_;
        } else {
            shots_.resize(taken_);  // cambió de tamaño a la mitad: se guarda lo que haya
        }
        if (taken_ == shots_.size()) state_ = State::Waiting, wait_ = 10;
    }
    static void dump(const fs::path& path, const Copy& c) {
        void* p = nullptr;
        HR(c.buffer->Map(0, nullptr, &p));
        if (FILE* f = _wfopen(path.c_str(), L"wb")) {
            const auto& t = c.at.Footprint;
            const UINT head[4] = {t.Width, t.Height, t.RowPitch, static_cast<UINT>(t.Format)};
            std::fwrite(head, 4, 4, f), std::fwrite(p, 1, static_cast<std::size_t>(c.buffer->GetDesc().Width), f), std::fclose(f);
        }
        const D3D12_RANGE none{};
        c.buffer->Unmap(0, &none);
    }
    void save() {
        work_.join();
        state_ = State::Saving;
        work_ = std::thread([this] {
            try {
                if (FILE* f = _wfopen((folder_ / L"frames.csv").c_str(), L"w")) {
                    std::fprintf(f, "frame,ms,sigue,generadas,adelanta,conSinInterfaz,profAncho,profAlto,vecAncho,vecAlto,%s", kColumns);
                    for (std::size_t n = 0; n < shots_.size(); ++n) {
                        const Shot& s = shots_[n];
                        std::fprintf(f, "%zu,%.3f,%d,%u,%d,%d,%u,%u,%u,%u,", n, s.ms, s.follows, s.what.count, s.what.ahead, s.withHudless, s.in.depth.width, s.in.depth.height, s.in.motion.width, s.in.motion.height);
                        write(f, s.in);
                    }
                    std::fclose(f);
                }
                if (FILE* f = _wfopen((folder_ / L"camaras.csv").c_str(), L"w")) {
                    std::lock_guard lock(givenMutex);
                    std::fprintf(f, "ms,trajoSinInterfaz,%s", kColumns);
                    for (const Given& g : given) std::fprintf(f, "%.3f,%d,", g.ms, g.hudless), write(f, g.in);
                    std::fclose(f);
                }
                for (std::size_t n = 0; n < shots_.size(); ++n) {
                    const auto name = [&](const wchar_t* what) { return folder_ / (std::to_wstring(n) + L"_" + what + L".raw"); };
                    dump(name(L"real"), shots_[n].real), dump(name(L"profundidad"), shots_[n].depth), dump(name(L"vectores"), shots_[n].motion);
                    if (shots_[n].withHudless) dump(name(L"sin_interfaz"), shots_[n].hudless);
                }
                const FrameInputs& a = shots_.front().in;
                const bool camera = a.forward.x || a.forward.y || a.forward.z;
                logLine("grabacion guardada: %zu frames; camara %s; imagen sin interfaz %s; campo de vision %.3f", shots_.size(), camera ? "si" : "no",
                        shots_.front().withHudless ? "si" : "no", a.cameraFov);
                beep(2);
            } catch (const std::exception& e) {
                logLine("ERROR al guardar la grabacion: %s", e.what());
            }
            shots_.clear();
            state_ = State::Idle;
        });
    }

    ComPtr<ID3D12Device> device_;
    std::unique_ptr<Interpolator> inner_;
    std::atomic<State> state_ = State::Idle;
    std::vector<Shot> shots_;  // del hilo que genera en Ready y Waiting; de work_ en los demás
    std::thread work_;
    fs::path folder_;
    std::size_t taken_ = 0;
    int frame_ = 0, at_ = 0, wait_ = 0;
    bool down_ = false;
};
}  // namespace

std::unique_ptr<Interpolator> createRecorder(ID3D12Device* device) { return std::make_unique<Recorder>(device); }

InputTextures inputTexturesNoted(GameApi api, const ffxDispatchDescFrameGenerationPrepare& d, UINT32 flags, const FfxApiResource& hudless, bool separateUi) {
    // Si el juego da la imagen sin interfaz, que cruce aunque el ajuste esté apagado: hay que grabarla.
    static std::atomic<bool> offered = false;
    if (hudless.resource) offered = true;
    InputTextures t = inputTextures(api, d, flags, hudless, separateUi || offered);
    std::lock_guard lock(givenMutex);
    given.push_back({nowMs(), t.values, hudless.resource != nullptr});
    if (given.size() > 200) given.pop_front();
    return t;
}
