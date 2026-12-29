// Pestaña en el menú de OptiScaler: lo nuestro y debajo lo de dlssg-to-xefg. Usa su API de plugins (terceros/dlssg-to-xefg/src/optiscaler_plugin.h).
// Se dibuja en el hilo del Present del juego: aquí solo se copian datos ya calculados.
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
        green("Generando 2x con XeFG");
    } else if (s.inputsFps > 0) {
        yellow("Solo frames reales: XeFG no está generando");
        menu->ItemTooltip("El motivo está más abajo, en Status, o en mgpu-xefg.log.");
    } else {
        yellow("Solo frames reales: el juego no manda datos");
        menu->ItemTooltip("Normal en los menús o con el frame generation apagado.\nSi pasa jugando, el motivo está en mgpu-xefg.log.");
    }
}

void drawNumbers(const PipelineSummary& s) {
    menu->Section("Último segundo");
    menu->Text(std::format("{:.1f} fps reales -> {:.1f} en pantalla", s.gameFps, s.screenFps).c_str());
    menu->Text(std::format("Latencia: {:.1f} ms (máxima {:.1f})", s.latencyMs, s.latencyMaxMs).c_str());
    menu->ItemTooltip("Desde que el juego entrega su frame hasta que se presenta en la segunda GPU.\n"
                      "No incluye lo que tarda el juego en hacerlo ni el monitor en mostrarlo.");
    if (s.generatedFps > 0) {
        menu->Text(std::format("Generado listo: {:.1f} ms", s.readyMs).c_str());
        menu->ItemTooltip("Desde que el juego entrega su frame hasta que el generado está listo.\n"
                          "Incluye esperar a la GPU del juego, cruzar de una GPU a la otra y generar.");
    }
    menu->Text(std::format("Ritmo: un frame cada {:.2f} ms, desviación {:.2f}, mayor hueco {:.1f}", s.gapMs, s.gapDeviationMs, s.gapMaxMs).c_str());
    menu->ItemTooltip("Menos desviación es más parejo. Es la hora en que se presenta, no la de la pantalla.");
    const unsigned lost = s.dropped + s.skipped + s.failed;
    const std::string text = std::format("Frames perdidos: {}", lost);
    if (lost) yellow(text.c_str());
    else menu->Text(text.c_str());
}

void drawTab(void*) {
    const OutputStatus status = statusBoard().read();
    menu->Section("Dos GPUs");
    const bool fresh = status.summaryAt && nowMs() - status.summaryAt < kStaleMs;
    if (fresh) drawState(status.summary);
    else menu->TextDisabled("Sin frames todavía");
    if (!status.outputGpu.empty()) {
        menu->Text(std::format("Juego: {}", status.gameGpu).c_str());
        menu->Text(std::format("Genera y presenta: {}", status.outputGpu).c_str());
    }
    menu->TextDisabled(std::format("mgpu-xefg {}", kVersion).c_str());
    if (fresh) drawNumbers(status.summary);
    if (generatorTab.draw) generatorTab.draw(generatorTab.userData);
}

}  // namespace

extern "C" __declspec(dllexport) bool OptiPluginInit(const OptiPluginApi* api, OptiPlugin* plugin) {
    if (!api || !plugin) return false;
    menu = api;
    const bool own = api->RegisterTab(plugin, "mgpu-xefg", "Frame generation en la segunda GPU", drawTab, nullptr);
    static OptiPluginApi forGenerator;  // la guarda y la usa siempre
    forGenerator = {};
    std::memcpy(&forGenerator, api, std::min<size_t>(api->size, sizeof(forGenerator)));
    forGenerator.size = std::min<decltype(forGenerator.size)>(api->size, sizeof(forGenerator));
    forGenerator.RegisterTab = keepGeneratorTab;
    const bool xefg = xefgPluginInit(&forGenerator, plugin);
    logLine("menú de OptiScaler: pestaña %s, ajustes de dlssg-to-xefg %s", own ? "sí" : "no", xefg ? "sí" : "no");
    return own;
}
