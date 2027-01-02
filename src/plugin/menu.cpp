// Nuestra pestaña en el menú de OptiScaler. En inglés, como el resto de ese menú.
// Lo de todos los días va arriba; lo de buscar problemas, detrás de "Show advanced".
#include "adapters/ngx/helix_interpolator.h"
#include "common/clock.h"
#include "common/log.h"
#include "plugin/assembly.h"
#include "plugin/experimental_menu.h"
#include "plugin/generators_menu.h"
#include "plugin/menu_ui.h"
#include "plugin/version.h"
#include "plugin/xefg_menu.h"

#include <ffx_api.h>
#include <ffx_framegeneration.h>

#include <algorithm>
#include <cmath>
#include <format>

namespace {

using ui::menu;
using ui::self;

constexpr char kMultiplierKey[] = "Multiplier";  // de 2 a 6, en [Plugin.mgpu-xefg]; solo si OptiScaler no lo elige
constexpr char kGeneratorKey[] = "Generator";    // el número de GeneratorKind
constexpr char kLowLatencyKey[] = "LowLatency";
// Se ve mal en Requiem (tarea 018), así que no se ofrece: solo aparece si el .ini ya la trae encendida.
bool offerLowLatency = false;
// OptiScaler elige el multiplicador, por su menú o por el del juego. Las versiones sin ese cambio no llaman.
std::atomic<bool> hostChooses = false;
bool showAdvanced = false;  // no se guarda

// Más viejo que esto, el resumen ya no describe lo que se ve.
constexpr double kStaleMs = 2500;

bool usesXefg() { return generatorKind() == GeneratorKind::Xefg; }
const GeneratorInfo& generator() { return infoOf(generatorKind()); }
unsigned mostGenerated() { return generatorKind() == GeneratorKind::Helix ? helixMaxGenerated() : generator().maxGenerated; }

void drawState(const PipelineSummary& s) {
    if (s.generatedFps > 0) {
        // Lo que sale de verdad, no lo elegido.
        const double real = std::max(1.0, s.screenFps - s.generatedFps);
        ui::green(std::format("Generating {:.0f}x with {}", 1 + s.generatedFps / real, generator().name));
    } else if (s.inputsFps > 0) {
        const std::string why = usesXefg() ? xefgProblem() : "";
        ui::yellow("Real frames only: " + (why.empty() ? std::string(generator().name) + " isn't generating" : why));
        ui::tooltip("There's more in mgpu-xefg.log.");
    } else {
        ui::yellow("Real frames only: the game sends no data");
        ui::tooltip("Normal in menus or with frame generation off.\nIf it happens while playing, the reason is in mgpu-xefg.log.");
    }
}

void drawOverload(const PipelineSummary& s) {
    if (s.suggestedCap <= 0) return;
    ui::red(std::format("Can't keep up: try capping the game at {:.0f} real fps", s.suggestedCap));
    ui::tooltip("Frames are being lost. The second GPU is at its limit, or VSync is holding it to the monitor's refresh rate.");
}

void drawNumbers(const PipelineSummary& s) {
    ui::text(std::format("{:.0f} real fps -> {:.0f} on screen", s.gameFps, s.screenFps));
    ui::text(std::format("Latency: {:.0f} ms", s.latencyMs));
    ui::tooltip("From the game's present until that frame is sent to the monitor.\n"
                "Leaves out the time the game took before that and the monitor's own.");
    if (const unsigned lost = s.dropped + s.skipped + s.failed) ui::yellow(std::format("Lost frames: {} in the last second", lost));
}

void drawStatus(const OutputStatus& status, bool fresh) {
    menu->Section("Status");
    if (fresh) {
        drawState(status.summary);
        drawOverload(status.summary);
        drawNumbers(status.summary);
    } else if (!status.problem.empty()) {
        ui::red("Not running: " + status.problem);
        ui::tooltip("The game goes on without the plugin. There's more in mgpu-xefg.log.");
    } else {
        ui::gray("No frames right now");
    }
    if (!status.outputGpu.empty()) {
        ui::gray(std::format("{} -> {}", status.gameGpu, status.outputGpu));
        const bool returns = gameGpuMonitor().monitor == MonitorPlace::GameGpu;
        ui::tooltip(returns ? "The first one runs the game and shows the image. The second one generates the frames and sends them back."
                            : "The first one runs the game. The second one generates the frames and sends everything to the monitor.");
        if (returns) {
            ui::yellow("Experimental: the monitor is on the game's GPU");
            ui::tooltip("More latency and fewer fps than with the monitor on the second GPU. See Experimental, below.");
        }
    }
}

void drawGenerator() {
    const char* names[kGenerators.size()];
    for (std::size_t i = 0; i < kGenerators.size(); ++i) names[i] = kGenerators[i].choice;
    int32_t current = static_cast<int32_t>(generatorKind().load());
    if (menu->Combo("Generator", &current, names, static_cast<int32_t>(kGenerators.size()), nullptr)) {
        chooseGenerator(static_cast<GeneratorKind>(current));
        menu->SetInt(self, kGeneratorKey, current);
    }
    ui::tooltip("What makes the generated frames. Changing it shows only real frames for a moment.\n\n"
                "XeFG: up to 6x. It handles the UI better in games that don't provide an image without it.\n"
                "FSR 3: only 2x, but lighter: more real fps before the second GPU falls short, and a bit less latency.\n"
                "HelixSR: the lightest, up to 6x. It generates at half resolution, so moving things look softer.\n"
                "It isn't included: you install it yourself, see the plugin's README.");
    if (const GeneratorProblem problem = generatorProblem(); !problem.why.empty()) {
        ui::red(std::format("{} failed, using XeFG", infoOf(problem.kind).name));
        ui::tooltip(problem.why + "\nPick it again to retry.");
    }
}

void drawMultiplier() {
    static const char* const kNames[] = {"2x", "3x", "4x", "5x", "6x"};
    static_assert(std::size(kNames) == kMaxGenerated);
    const bool onlyOne = generator().maxGenerated == 1;
    int32_t current = onlyOne ? 0 : static_cast<int32_t>(generatedPerFrame()) - 1;
    menu->Disabled(hostChooses || onlyOne);
    if (menu->Combo("Multiplier", &current, kNames, static_cast<int32_t>(std::size(kNames)), nullptr)) {
        generatedPerFrame() = static_cast<unsigned>(current) + 1;
        menu->SetInt(self, kMultiplierKey, current + 2);
    }
    ui::tooltip(onlyOne     ? "FSR 3 only does 2x. For more, pick XeFG."
                : hostChooses ? "Change it with Frame Gen, in OptiScaler's FSR FG Settings. Default there follows the game's own menu."
                            : "Real fps times this should stay below the monitor's refresh rate. Test FG limit helps to pick it.\n"
                              "It doesn't make the game respond faster. OptiScaler's own counter keeps saying x2.");
    menu->Disabled(false);
    // OptiScaler reparte su límite de fps entre las imágenes que cree que salen. Uno que no pregunte por el máximo de
    // ahora se queda con lo elegido, y frenaría el juego de más.
    if (const unsigned asked = generatedPerFrame(); hostChooses && asked > mostGenerated()) {
        ui::yellow(std::format("Set OptiScaler's Frame Gen to {}x too", mostGenerated() + 1));
        ui::tooltip(std::format("It's at {}x, more than {} can do. OptiScaler's FPS limit would count frames that don't exist\n"
                                "and slow the game down too much.", asked + 1, generator().name));
    }
}

void drawLowLatency() {
    bool on = lowLatency();
    if (menu->Checkbox("Low latency", &on)) {
        lowLatency() = on;
        menu->SetBool(self, kLowLatencyKey, on);
        logLine("low latency: %s", on ? "yes" : "no");
    }
    ui::tooltip("Shows each real frame as soon as it arrives and predicts the ones after it, instead of holding it back.\n"
                "Latency gets close to having frame generation off. The cost: trails behind moving things,\n"
                "and it can overshoot when the camera stops or turns suddenly. Worse with few real fps.");
}

void drawSettings() {
    menu->Section("Settings");
    drawGenerator();
    drawMultiplier();
    if (!usesXefg()) return drawUiHandling(generator().name);
    if (offerLowLatency) drawLowLatency();
    drawXefgSettings();
}

void drawLimitTest(unsigned refreshHz) {
    menu->Section("FG limit");
    const LimitTest::Status s = limitTest().read();
    if (menu->Button(s.testing ? "Stop" : "Test FG limit")) limitTest().toggle(mostGenerated());
    ui::tooltip("How many fps the second GPU can take at this resolution. Takes about 15 seconds:\n"
                "start it while playing, with frame generation on. The multiplier changes meanwhile.");
    if (s.testing) ui::yellow(std::format("Testing {}x...", s.testing + 1));
    for (unsigned n = 1; n <= kMaxGenerated; ++n) {
        const double real = s.realFps(n);
        if (real <= 0) continue;
        ui::text(std::format("{}x: up to {:.0f} real fps ({}) -> {:.0f} on screen", n + 1, real, s.byCopies[n - 1] ? "copies" : "generator", real * (n + 1)));
        ui::tooltip(s.byCopies[n - 1] ? "Limited by the copies between the two GPUs. A faster generator or a lower network resolution won't give more fps here."
                                      : "Limited by the generator. A faster one or a lower network resolution can give more fps here.");
        const double byMonitor = refreshHz ? static_cast<double>(refreshHz) / (n + 1) : real;
        menu->SameLine();
        ui::gray(byMonitor < real ? std::format("cap at {:.0f} ({} Hz)", std::floor(byMonitor), refreshHz) : std::format("cap at {:.0f} (GPU)", std::floor(real)));
        ui::tooltip("The real fps to cap the game at: what the monitor or the GPU can take, whichever is lower.");
    }
}

void drawDetails(const PipelineSummary& s) {
    ui::text(std::format("Pacing: a frame every {:.2f} ms, deviation {:.2f}, longest gap {:.1f}", s.gapMs, s.gapDeviationMs, s.gapMaxMs));
    ui::tooltip("Less deviation is smoother. Measured at present, not on the monitor.");
    ui::text(s.generatedFps > 0 ? std::format("Latency: {:.1f} ms, max {:.1f}, generated frame ready at {:.1f}", s.latencyMs, s.latencyMaxMs, s.readyMs)
                                : std::format("Latency: {:.1f} ms, max {:.1f}", s.latencyMs, s.latencyMaxMs));
    ui::tooltip("Ready: from the game's present until the generated frame is done. Includes waiting for the game's GPU,\n"
                "crossing to the other GPU and generating.");
}

void drawAdvanced(const OutputStatus& status, bool fresh) {
    menu->Section("Advanced");
    menu->Checkbox("Show advanced", &showAdvanced);
    ui::tooltip("For comparing or finding a problem. Nothing here is needed to play.");
    if (showAdvanced) {
        if (usesXefg()) drawXefgAdvanced();
        menu->Section("Details");
        if (fresh) drawDetails(status.summary);
        if (usesXefg()) {
            drawXefgDetails();
            drawXefgSpeedTest();
        }
    }
    menu->Separator();
    ui::gray(std::format("mgpu-xefg {}", kVersion));
    switch (generatorKind()) {
        case GeneratorKind::Fsr3: return drawFsr3Credits();
        case GeneratorKind::Helix: return drawHelixCredits();
        default: return drawXefgCredits();
    }
}

void drawTab(void*) {
    const OutputStatus status = statusBoard().read();
    const bool fresh = status.summaryAt && nowMs() - status.summaryAt < kStaleMs;
    drawStatus(status, fresh);
    drawSettings();
    drawLimitTest(status.refreshHz);
    drawExperimental();
    drawAdvanced(status, fresh);
}

}  // namespace

// Opcionales, en plugin_sdk/optiscaler_plugin.h de OptiScaler (parche 0005): así el multiplicador sale de su
// menú o del juego. La primera la pide al cargar el plugin; la otra llega desde los hilos del juego.
extern "C" __declspec(dllexport) uint32_t OptiFgMaxGeneratedFrames() {
    hostChooses = true;
    return kMaxGenerated;
}
// Parche 0012: el máximo del generador elegido, que cambia con el menú. Llega con cada frame.
extern "C" __declspec(dllexport) uint32_t OptiFgCurrentMaxGeneratedFrames() { return mostGenerated(); }
extern "C" __declspec(dllexport) void OptiFgSetGeneratedFrames(uint32_t count) {
    generatedPerFrame() = std::clamp(count, 1u, kMaxGenerated);
    logLine("OptiScaler asks for %ux", generatedPerFrame() + 1);
}

// Opcional, parche 0013: el nombre para el contador de fps. Con cada cuadro del menú.
extern "C" __declspec(dllexport) const char* OptiFgCurrentName() { return generator().inCounter; }

// Opcional, parche 0006: OptiScaler no recrea el contexto cuando el juego la cambia. Aquí no se usa: a
// dlssg-to-xefg no se le pasa, y la red normal de XeFG da lo mismo con cualquier cámara (GetProjectionMatrix).
// A FSR 3 sí le importa, pero reconoce la cámara sin plano lejano por los números que llegan (cameraOf).
// Async tampoco: no hay nada que activar, generar ya va en otra GPU. Con eso OptiScaler esconde la casilla (parche 0007).
extern "C" __declspec(dllexport) uint32_t OptiFgUnusedCreateFlags() {
    return FFX_FRAMEGENERATION_ENABLE_DEPTH_INFINITE | FFX_FRAMEGENERATION_ENABLE_ASYNC_WORKLOAD_SUPPORT;
}

extern "C" __declspec(dllexport) bool OptiPluginInit(const OptiPluginApi* api, OptiPlugin* plugin) {
    if (!api || !plugin) return false;
    menu = api;
    self = plugin;
    generatedPerFrame() = std::clamp(api->GetInt(plugin, kMultiplierKey, 2), 2, 1 + static_cast<int>(kMaxGenerated)) - 1;
    const int kind = api->GetInt(plugin, kGeneratorKey, 0);
    if (kind > 0 && kind < static_cast<int>(kGenerators.size())) chooseGenerator(static_cast<GeneratorKind>(kind));
    offerLowLatency = api->GetBool(plugin, kLowLatencyKey, false);
    lowLatency() = offerLowLatency;
    if (lowLatency()) logLine("low latency: yes");
    const bool xefg = loadXefgSettings(api, plugin);
    const bool own = api->RegisterTab(plugin, "mgpu-xefg", "Frame generation on the second GPU", drawTab, nullptr);
    loadExperimental();
    logLine("OptiScaler menu: tab %s, dlssg-to-xefg settings %s", own ? "yes" : "no", xefg ? "yes" : "no");
    return own;
}
