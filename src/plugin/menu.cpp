// Pestaña en el menú de OptiScaler: lo nuestro y debajo lo de dlssg-to-xefg. Usa su API de plugins (terceros/dlssg-to-xefg/src/optiscaler_plugin.h).
// En inglés, como el resto de ese menú. Se dibuja en el hilo del Present del juego: aquí solo se copian datos ya calculados.
#include "adapters/xefg/hudless.h"
#include "adapters/xefg/xefg_interpolator.h"
#include "common/clock.h"
#include "common/log.h"
#include "plugin/assembly.h"
#include "plugin/version.h"

#include "optiscaler_plugin.h"

#include <ffx_api.h>
#include <ffx_framegeneration.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>

// La pestaña de dlssg-to-xefg (Plugin.cpp), renombrada en CMakeLists.txt para no chocar con la nuestra.
extern "C" bool xefgPluginInit(const OptiPluginApi* api, OptiPlugin* plugin);

namespace {

const OptiPluginApi* menu = nullptr;
OptiPlugin* self = nullptr;
constexpr char kMultiplierKey[] = "Multiplier";  // de 2 a 6, en [Plugin.mgpu-xefg]; solo si OptiScaler no lo elige
constexpr char kLowLatencyKey[] = "LowLatency";
// Se ve mal en Requiem (tarea 018), así que no se ofrece: solo aparece si el .ini ya la trae encendida.
bool offerLowLatency = false;
constexpr char kNetworkDetailKey[] = "NetworkDetail";  // el número de NetworkDetail
// OptiScaler elige el multiplicador, por su menú o por el del juego. Las versiones sin ese cambio no llaman.
std::atomic<bool> hostChooses = false;

// dlssg-to-xefg pide su propia pestaña; en vez de dársela, la nuestra dibuja lo suyo al final.
struct {
    OptiDrawTabFn draw = nullptr;
    void* userData = nullptr;
} generatorTab;

bool keepGeneratorTab(OptiPlugin*, const char*, const char*, OptiDrawTabFn draw, void* userData) {
    generatorTab = {draw, userData};
    return draw != nullptr;
}

// Más viejo que esto, el resumen ya no describe lo que se ve.
constexpr double kStaleMs = 2500;

void green(const char* text) { menu->TextColored(0.45f, 0.85f, 0.45f, 1.0f, text); }
void yellow(const char* text) { menu->TextColored(1.0f, 0.8f, 0.3f, 1.0f, text); }

void drawState(const PipelineSummary& s) {
    if (s.generatedFps > 0) {
        // Lo que sale de verdad, no lo elegido.
        const double real = std::max(1.0, s.screenFps - s.generatedFps);
        green(std::format("Generating {:.0f}x with XeFG", 1 + s.generatedFps / real).c_str());
    } else if (s.inputsFps > 0) {
        yellow("Real frames only: XeFG isn't generating");
        menu->ItemTooltip("The reason is below, in Status, or in mgpu-xefg.log.");
    } else {
        yellow("Real frames only: the game sends no data");
        menu->ItemTooltip("Normal in menus or with frame generation off.\nIf it happens while playing, the reason is in mgpu-xefg.log.");
    }
}

void drawOverload(const PipelineSummary& s) {
    if (s.suggestedCap <= 0) return;
    menu->TextColored(1.0f, 0.4f, 0.35f, 1.0f, "Can't keep up: frames are being lost");
    menu->ItemTooltip("The second GPU is at its limit, or VSync is holding it to the monitor's refresh rate.");
    yellow(std::format("Try capping the game at {:.0f} real fps", s.suggestedCap).c_str());
}

void drawNumbers(const PipelineSummary& s) {
    menu->Section("Last second");
    menu->Text(std::format("{:.1f} real fps -> {:.1f} on screen", s.gameFps, s.screenFps).c_str());
    menu->Text(std::format("Latency: {:.1f} ms (max {:.1f})", s.latencyMs, s.latencyMaxMs).c_str());
    menu->ItemTooltip("From the game's present to that frame's present on the second GPU.\n"
                      "Leaves out the time the game took before that and the monitor's own.");
    if (s.generatedFps > 0) {
        menu->Text(std::format("Generated frame ready: {:.1f} ms", s.readyMs).c_str());
        menu->ItemTooltip("From the game's present until the generated frame is done.\n"
                          "Includes waiting for the game's GPU, crossing to the other GPU and generating.");
    }
    menu->Text(std::format("Pacing: a frame every {:.2f} ms, deviation {:.2f}, longest gap {:.1f}", s.gapMs, s.gapDeviationMs, s.gapMaxMs).c_str());
    menu->ItemTooltip("Less deviation is smoother. Measured at present, not on the monitor.");
    const unsigned lost = s.dropped + s.skipped + s.failed;
    const std::string text = std::format("Lost frames: {}", lost);
    if (lost) yellow(text.c_str());
    else menu->Text(text.c_str());
}

void drawMultiplier() {
    if (hostChooses) {
        menu->Text(std::format("Multiplier: {}x", generatedPerFrame() + 1).c_str());
        menu->ItemTooltip("Change it with Frame Gen, in FSR FG Settings. Default there follows the game's own menu.");
        return;
    }
    static const char* const kNames[] = {"2x", "3x", "4x", "5x", "6x"};
    static_assert(std::size(kNames) == kMaxGenerated);
    int32_t current = static_cast<int32_t>(generatedPerFrame()) - 1;
    if (menu->Combo("Multiplier", &current, kNames, static_cast<int32_t>(std::size(kNames)), nullptr)) {
        generatedPerFrame() = static_cast<unsigned>(current) + 1;
        menu->SetInt(self, kMultiplierKey, current + 2);
    }
    menu->ItemTooltip("Real fps times this should stay below the monitor's refresh rate. Test FG limit helps to pick it.\n"
                      "It doesn't make the game respond faster. OptiScaler's own counter keeps saying x2.");
}

void drawLowLatency() {
    bool on = lowLatency();
    if (menu->Checkbox("Low latency", &on)) {
        lowLatency() = on;
        menu->SetBool(self, kLowLatencyKey, on);
        logLine("latencia baja: %s", on ? "sí" : "no");
    }
    menu->ItemTooltip("Shows each real frame as soon as it arrives and predicts the ones after it, instead of holding it back.\n"
                      "Latency gets close to having frame generation off. The cost: trails behind moving things,\n"
                      "and it can overshoot when the camera stops or turns suddenly. Worse with few real fps.");
}

void drawNetworkDetail() {
    // Cortos: con más de unos 28 caracteres no caben en la lista cerrada.
    static const char* const kNames[] = {"Full (original)", "3/4 (recommended)", "3/4, sides 1/2 (4x and up)", "1/2 (fastest)"};
    static_assert(std::size(kNames) == kNetworkDetails);
    int32_t current = static_cast<int32_t>(networkDetail().load());
    if (menu->Combo("Network resolution", &current, kNames, kNetworkDetails, nullptr)) {
        networkDetail() = static_cast<NetworkDetail>(current);
        menu->SetInt(self, kNetworkDetailKey, current);
        logLine("resolución de la red: %s", kNames[current]);
    }
    menu->ItemTooltip("Runs XeFG's heaviest part at a lower resolution: faster, with a bit less latency and room for more fps.\n\n"
                      "Full: XeFG as it comes.\n"
                      "3/4: a good pick for any multiplier. Faster, with no quality loss in our tests.\n"
                      "3/4, sides 1/2: for 4x and up, if the GPU falls short. Softer edges on moving things in the frames\n"
                      "away from the middle. In 2x it's the same as 3/4.\n"
                      "1/2: when nothing else keeps up. In 2x it's where it could show the most.\n\n"
                      "Only for GPUs on DP4a, like the RX 6000 series. From Valarck's fork.");
}

void drawHudless() {
    if (wantsHudless()) menu->Text(isHudlessArriving() ? "UI: kept still, from the game's HUDless image" : "UI: interpolated, the HUDless image isn't usable (see the log)");
    else menu->Text(isHudlessOffered() ? "UI: interpolated with the scene" : "UI: interpolated, the game gives no HUDless image");
    menu->ItemTooltip("Change it with UI interpolation, below. Off keeps the UI from being warped, but the image without it has\n"
                      "to cross to the second GPU too: about 3 ms more latency. If the image looks doubled or wrong, turn it\n"
                      "back on: ReShade or an HDR mod can make both images too different.");
}

void drawLimitTest(unsigned refreshHz) {
    menu->Section("FG limit");
    const LimitTest::Status s = limitTest().read();
    if (menu->Button(s.testing ? "Stop" : "Test FG limit")) limitTest().toggle();
    menu->ItemTooltip("How many fps the second GPU can take at this resolution. Takes about 15 seconds:\n"
                      "start it while playing, with frame generation on. The multiplier changes meanwhile.");
    if (s.testing) yellow(std::format("Testing {}x...", s.testing + 1).c_str());
    for (unsigned n = 1; n <= kMaxGenerated; ++n) {
        const double real = s.realFps(n);
        if (real <= 0) continue;
        menu->Text(std::format("{}x: up to {:.0f} real fps -> {:.0f} on screen", n + 1, real, real * (n + 1)).c_str());
        const double byMonitor = refreshHz ? static_cast<double>(refreshHz) / (n + 1) : real;
        menu->SameLine();
        menu->TextDisabled(byMonitor < real ? std::format("cap at {:.0f} ({} Hz)", std::floor(byMonitor), refreshHz).c_str()
                                             : std::format("cap at {:.0f} (GPU)", std::floor(real)).c_str());
        menu->ItemTooltip("The real fps to cap the game at: what the monitor or the GPU can take, whichever is lower.");
    }
}

void drawTab(void*) {
    const OutputStatus status = statusBoard().read();
    menu->Section("Dual GPU");
    const bool fresh = status.summaryAt && nowMs() - status.summaryAt < kStaleMs;
    if (fresh) {
        drawState(status.summary);
        drawOverload(status.summary);
    } else {
        menu->TextDisabled("No frames right now");
    }
    if (!status.outputGpu.empty()) {
        menu->Text(std::format("Game: {}", status.gameGpu).c_str());
        menu->Text(std::format("Generates and presents: {}", status.outputGpu).c_str());
    }
    drawMultiplier();
    if (offerLowLatency) drawLowLatency();
    drawNetworkDetail();
    drawHudless();
    menu->TextDisabled(std::format("mgpu-xefg {}", kVersion).c_str());
    if (fresh) drawNumbers(status.summary);
    drawLimitTest(status.refreshHz);
    if (generatorTab.draw) generatorTab.draw(generatorTab.userData);
}

}  // namespace

// Opcionales, en plugin_sdk/optiscaler_plugin.h de OptiScaler (parche 0005): así el multiplicador sale de su
// menú o del juego. Llegan desde los hilos del juego.
extern "C" __declspec(dllexport) uint32_t OptiFgMaxGeneratedFrames() { return kMaxGenerated; }
extern "C" __declspec(dllexport) void OptiFgSetGeneratedFrames(uint32_t count) {
    hostChooses = true;
    generatedPerFrame() = std::clamp(count, 1u, kMaxGenerated);
    logLine("OptiScaler pide %ux", generatedPerFrame() + 1);
}

// Opcional, parche 0006: OptiScaler no recrea el contexto cuando el juego la cambia. Aquí no se usa: a
// dlssg-to-xefg no se le pasa, y la red normal de XeFG da lo mismo con cualquier cámara (GetProjectionMatrix).
// Async tampoco: no hay nada que activar, generar ya va en otra GPU. Con eso OptiScaler esconde la casilla (parche 0007).
extern "C" __declspec(dllexport) uint32_t OptiFgUnusedCreateFlags() {
    return FFX_FRAMEGENERATION_ENABLE_DEPTH_INFINITE | FFX_FRAMEGENERATION_ENABLE_ASYNC_WORKLOAD_SUPPORT;
}

extern "C" __declspec(dllexport) bool OptiPluginInit(const OptiPluginApi* api, OptiPlugin* plugin) {
    if (!api || !plugin) return false;
    menu = api;
    self = plugin;
    generatedPerFrame() = std::clamp(api->GetInt(plugin, kMultiplierKey, 2), 2, 1 + static_cast<int>(kMaxGenerated)) - 1;
    offerLowLatency = api->GetBool(plugin, kLowLatencyKey, false);
    lowLatency() = offerLowLatency;
    if (lowLatency()) logLine("latencia baja: sí");
    const int detail = std::clamp(api->GetInt(plugin, kNetworkDetailKey, 0), 0, kNetworkDetails - 1);
    networkDetail() = static_cast<NetworkDetail>(detail);
    if (detail) logLine("resolución de la red: nivel %d", detail);
    const bool own = api->RegisterTab(plugin, "mgpu-xefg", "Frame generation on the second GPU", drawTab, nullptr);
    static OptiPluginApi forGenerator;  // la guarda y la usa siempre
    forGenerator = {};
    std::memcpy(&forGenerator, api, std::min<size_t>(api->size, sizeof(forGenerator)));
    forGenerator.size = std::min<decltype(forGenerator.size)>(api->size, sizeof(forGenerator));
    forGenerator.RegisterTab = keepGeneratorTab;
    const bool xefg = xefgPluginInit(&forGenerator, plugin);
    logLine("menú de OptiScaler: pestaña %s, ajustes de dlssg-to-xefg %s", own ? "sí" : "no", xefg ? "sí" : "no");
    return own;
}
