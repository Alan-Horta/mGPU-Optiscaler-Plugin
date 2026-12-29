// Pestaña en el menú de OptiScaler: lo nuestro y debajo lo de dlssg-to-xefg. Usa su API de plugins (terceros/dlssg-to-xefg/src/optiscaler_plugin.h).
// En inglés, como el resto de ese menú. Se dibuja en el hilo del Present del juego: aquí solo se copian datos ya calculados.
#include "common/clock.h"
#include "common/log.h"
#include "plugin/assembly.h"
#include "plugin/version.h"

#include "optiscaler_plugin.h"

#include <algorithm>
#include <cstring>
#include <format>

// La pestaña de dlssg-to-xefg (Plugin.cpp), renombrada en CMakeLists.txt para no chocar con la nuestra.
extern "C" bool xefgPluginInit(const OptiPluginApi* api, OptiPlugin* plugin);

namespace {

const OptiPluginApi* menu = nullptr;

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
        green("Generating 2x with XeFG");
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
    menu->TextDisabled(std::format("mgpu-xefg {}", kVersion).c_str());
    if (fresh) drawNumbers(status.summary);
    if (generatorTab.draw) generatorTab.draw(generatorTab.userData);
}

}  // namespace

extern "C" __declspec(dllexport) bool OptiPluginInit(const OptiPluginApi* api, OptiPlugin* plugin) {
    if (!api || !plugin) return false;
    menu = api;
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
