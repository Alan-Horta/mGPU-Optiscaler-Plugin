// Usa los ajustes de dlssg-to-xefg (Plugin.h) y los guarda con sus mismos nombres; no dibuja la pestaña de Plugin.cpp,
// que repetía lo nuestro.
#include "plugin/xefg_menu.h"

#include "adapters/xefg/hudless.h"
#include "adapters/xefg/reporte.h"
#include "adapters/xefg/xefg_interpolator.h"
#include "common/log.h"

#include "Build.h"
#include "NetworkPort.h"
#include "Plugin.h"
#include "Settings.h"
#include "SpeedTest.h"
#include "Timing.h"
#include "XeFG.h"
#include "XeFGModels.h"

#include <algorithm>
#include <cstring>
#include <format>
#include <iterator>

// OptiPluginInit de dlssg-to-xefg, renombrada en CMakeLists.txt para no chocar con la nuestra.
extern "C" bool xefgPluginInit(const OptiPluginApi* api, OptiPlugin* plugin);

namespace {

using ui::menu;
using ui::self;
using Plugin::options;
using Plugin::WaveMatrices;

constexpr char kNetworkDetailKey[] = "NetworkDetail";  // el número de NetworkDetail

// Su pestaña no se registra: aquí se dibujan sus ajustes.
bool ignoreTab(OptiPlugin*, const char*, const char*, OptiDrawTabFn, void*) { return true; }

// Apaga los controles que dibuje quien la tiene. Disabled es un interruptor, no una pila: no se anidan.
class Lock {
public:
    explicit Lock(bool locked) { menu->Disabled(locked); }
    ~Lock() { menu->Disabled(false); }
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
};

// Una variable de entorno DLSSG_TO_XEFG_<name> manda sobre el menú.
bool isFixed(const char* name) { return Settings::Variable(name).has_value(); }
bool isTweakFixed(const char* name) { return options.stock || isFixed(name); }
std::string fixedNote(bool fixed) { return fixed ? "Fixed by an environment variable (DLSSG_TO_XEFG_...).\n" : ""; }

const char* variantName(WaveMatrix::Path path) {
    switch (path) {
        case WaveMatrix::Path::DotProduct: return "DP4a (AMD)";
        case WaveMatrix::Path::AmdIntrinsics: return "WMMA (AMD)";
        case WaveMatrix::Path::CooperativeMatrix: return "Coop matrix";
        case WaveMatrix::Path::Cuda: return "Cuda (Nvidia)";
        default: return "Stock";
    }
}

std::string modelName(int32_t id) {
    const auto& model = XeFGModels::Get(id);
    return std::format("{}, {}", model.id, Plugin::hasXmx ? model.name : model.nameNoXmx);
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
    ui::tooltip("Runs XeFG's heaviest part at a lower resolution: faster, with a bit less latency and room for more fps.\n\n"
                "Full: XeFG as it comes.\n"
                "3/4: a good pick for any multiplier. Faster, with no quality loss in our tests.\n"
                "3/4, sides 1/2: for 4x and up, if the GPU falls short. Softer edges on moving things in the frames\n"
                "away from the middle. In 2x it's the same as 3/4.\n"
                "1/2: when nothing else keeps up. In 2x it's where it could show the most.\n\n"
                "Only for GPUs on DP4a, like the RX 6000 series. From Valarck's fork.");
}

bool cleansUi() { return XeFGModels::Get(latestReport().model).cleanUi && options.cleanUi && options.uiInterpolation; }

void drawCleanUiStrength() {
    const bool fixed = isTweakFixed("CLEAN_UI_STRENGTH");
    const Lock lock(fixed || !cleansUi());
    int32_t strength = options.cleanUiStrength;
    if (menu->SliderInt("Cleaner UI strength", &strength, 0, 200, "%d%%")) {
        options.cleanUiStrength = std::clamp(strength, 0, 200);
        menu->SetInt(self, "CleanUiStrength", options.cleanUiStrength);
    }
    ui::tooltip(fixedNote(fixed) + "UI that stands still over a moving scene no longer fades or flickers in generated frames.\n"
                                   "100% is the default, 0% is off. Higher finds more UI, like see-through panels, but may take parts\n"
                                   "of the scene for UI. Only while the UI is interpolated.");
}

void drawSharperEdge() {
    const bool fixed = isTweakFixed("SHARPER_EDGE");
    const Lock lock(fixed);
    bool on = options.sharperEdge;
    if (menu->Checkbox("Sharper edge", &on)) {
        options.sharperEdge = on;
        menu->SetBool(self, "SharperEdge", on);
    }
    ui::tooltip(fixedNote(fixed) + "Less blur near the edges of the screen in generated frames. Clearer in motion, but the line where\n"
                                   "the detail ends can be easier to see.");
}

void drawUiInterpolation() {
    const bool fixed = isFixed("UI_INTERPOLATION"), offered = isHudlessOffered();
    {
        const Lock lock(fixed || !offered);
        bool on = !offered || options.uiInterpolation;
        if (menu->Checkbox("UI interpolation", &on)) {
            options.uiInterpolation = on;
            menu->SetBool(self, "UiInterpolation", on);
        }
        ui::tooltip(fixedNote(fixed) +
                    (offered ? "On: the UI moves with the scene.\n"
                               "Off: it's kept still, taken from the game's image without UI. That image has to cross to the second GPU\n"
                               "too: about 3 ms more latency. If it looks doubled or wrong, turn this back on: ReShade or an HDR mod can\n"
                               "make both images too different."
                             : "The UI moves with the scene. This game gives no image without UI to keep it still."));
    }
    if (wantsHudless() && !isHudlessArriving()) {
        ui::yellow("The game's image without UI isn't usable");
        ui::tooltip("The UI is interpolated anyway. The reason is in mgpu-xefg.log.");
    }
}

// Solo en Intel hay de dónde escoger.
void drawModel() {
    if (!Plugin::intel) return;
    static constexpr int32_t kModels[] = {0, XeFGModels::Cm, XeFGModels::Hlsl};
    std::string names[std::size(kModels)];
    const char* items[std::size(kModels)];
    bool off[std::size(kModels)]{};
    int32_t current = 0;
    for (std::size_t i = 0; i < std::size(kModels); ++i) {
        names[i] = kModels[i] ? modelName(kModels[i]) : "Auto";
        items[i] = names[i].c_str();
        off[i] = kModels[i] == XeFGModels::Cm && (Plugin::cmFailed || !Plugin::cmModel);
        if (kModels[i] == options.model) current = static_cast<int32_t>(i);
    }
    const bool fixed = isFixed("MODEL");
    const Lock lock(fixed);
    if (menu->Combo("Model", &current, items, static_cast<int32_t>(std::size(kModels)), off)) {
        options.model = kModels[current];
        menu->SetInt(self, "Model", kModels[current]);
        // La casilla de versiones viejas, apagada, mandaría sobre Auto.
        if (!menu->GetBool(self, "XmxNetwork", true)) menu->SetBool(self, "XmxNetwork", true);
    }
    ui::tooltip(fixedNote(fixed) + "Which of XeFG's networks runs. The image is the same but for Cleaner UI, which is only for 18.\n"
                                   "17: only on Intel GPUs. 18: any GPU, with all the speedups. Auto: 17 where it can run.\n"
                                   "A grayed 17 can't run here or couldn't start, see the log.");
}

void drawVariant() {
    // Sin lo de Vulkan: en la GPU que presenta XeFG siempre va en DirectX 12.
    static const char* const kNames[] = {"Stock", "Auto", "DP4a (AMD)", "WMMA (AMD)", "Cuda (Nvidia)"};
    static constexpr WaveMatrices kValues[] = {WaveMatrices::Off, WaveMatrices::Auto, WaveMatrices::DotProduct, WaveMatrices::AmdIntrinsics, WaveMatrices::Cuda};
    static_assert(std::size(kNames) == std::size(kValues));
    const bool noDot = Plugin::dotProducts != Plugin::Xmx::Supported;
    const bool noWmma = Plugin::amdIntrinsics == Plugin::Xmx::Unsupported;
    const bool noCuda = Plugin::cuda != Plugin::Xmx::Supported;
    const bool none = noDot && noWmma && noCuda;
    const bool off[] = {false, none, noDot, noWmma, noCuda};
    const bool fixed = isTweakFixed("VARIANT") || Settings::Off("PORT");
    const Lock lock(fixed || none);
    const auto found = std::ranges::find(kValues, Plugin::ForApi(options.waveMatrices, false));
    int32_t current = found == std::end(kValues) ? 1 : static_cast<int32_t>(found - kValues);
    if (menu->Combo("Variant", &current, kNames, static_cast<int32_t>(std::size(kNames)), off)) {
        options.waveMatrices = kValues[current];
        menu->SetInt(self, "WaveMatrices", static_cast<int32_t>(kValues[current]));
    }
    ui::tooltip(fixedNote(fixed) + (none ? "This GPU or driver can't run any of dlssg-to-xefg's own kernels, so XeFG's shaders run."
                                         : "What runs the network, with the same image. Leave it on Auto unless you're comparing. The grayed ones\n"
                                           "can't run here.\n"
                                           "Stock: XeFG's own shaders. DP4a: RX 6000. WMMA: RX 7000 and 9000. Cuda: Nvidia RTX."));
}

void drawDebugViews() {
    {
        const Lock lock(!cleansUi());
        bool on = options.cleanUiOverlay;
        if (menu->Checkbox("Show what Cleaner UI finds", &on)) options.cleanUiOverlay = on;
        ui::tooltip("Colors it, only in generated frames, so it flickers. Not saved.\n"
                    "Green: UI that is held. Yellow: found too, but it changes or is next to UI, so it's interpolated.\n"
                    "Purple: a see-through panel. Blue: scene that a copy of the UI is kept out of.");
    }
    bool lines = options.debugLines;
    if (menu->Checkbox("Debug lines", &lines)) options.debugLines = lines;
    ui::tooltip("XeFG draws lines into the frames it generated. Not saved.");
}

}  // namespace

bool loadXefgSettings(const OptiPluginApi* api, OptiPlugin* plugin) {
    const int detail = std::clamp(api->GetInt(plugin, kNetworkDetailKey, 0), 0, kNetworkDetails - 1);
    networkDetail() = static_cast<NetworkDetail>(detail);
    if (detail) logLine("resolución de la red: nivel %d", detail);
    static OptiPluginApi forGenerator;  // la guarda y la usa siempre
    forGenerator = {};
    std::memcpy(&forGenerator, api, std::min<size_t>(api->size, sizeof(forGenerator)));
    forGenerator.size = std::min<decltype(forGenerator.size)>(api->size, sizeof(forGenerator));
    forGenerator.RegisterTab = ignoreTab;
    return xefgPluginInit(&forGenerator, plugin);
}

std::string xefgProblem() {
    if (XeFG::State() == XeFG::LoadState::Failed) return "no compatible libxess_fg.dll";
    const Plugin::Status last = latestReport();
    if (last.failed) return last.problem.empty() ? "XeFG couldn't start" : "XeFG couldn't start: " + last.problem;
    return last.problem;
}

void drawXefgSettings() {
    drawNetworkDetail();
    drawCleanUiStrength();
    drawSharperEdge();
    drawUiInterpolation();
}

void drawXefgAdvanced() {
    drawModel();
    drawVariant();
    drawDebugViews();
}

void drawXefgDetails() {
    if (XeFG::State() != XeFG::LoadState::Loaded) return;
    Timing::TabDrawn();  // solo mide la GPU mientras alguien lo mira
    const Plugin::Status last = latestReport();
    if (const auto time = Timing::Get(); time.generated && !SpeedTest::Running()) {
        ui::text(std::format("GPU time: {:.2f} ms per generated frame, {:.2f} per real one", time.perGenerated, time.perReal));
        ui::tooltip("What generating takes on the second GPU, average of the last 60 real frames.");
    }
    const auto& library = XeFG::Library();
    std::string line = std::format("XeFG {}.{}.{}", library.major, library.minor, library.patch);
    if (last.width) {
        line += std::format(", model {}, {}", modelName(last.model), variantName(last.waveMatrix));
        line += std::format(", {}x{}{}", last.width, last.height, last.hdr16 ? ", 16-bit HDR" : "");
    }
    ui::text(line);
    if (const auto progress = NetworkPort::Progress(); progress.total) ui::text(std::format("Preparing kernels: {}/{}", progress.done, progress.total));
}

void drawXefgSpeedTest() {
    const SpeedTest::View view = SpeedTest::Get();
    if (view.state == SpeedTest::State::Idle) {
        if (menu->Button("Test speedups")) SpeedTest::Start();
        ui::tooltip("What each of dlssg-to-xefg's speedups is worth on your GPU. Takes about a minute: close the menu and keep\n"
                    "playing, in a scene that stays about the same. It ends by itself and changes no settings.");
        if (!view.message.empty()) ui::gray(view.message);
    } else {
        if (menu->Button("Stop##speedups")) SpeedTest::Stop();
        ui::yellow(view.state == SpeedTest::State::Waiting     ? "Waiting for generated frames: close the menu and play"
                   : view.state == SpeedTest::State::Preparing ? "Preparing, keep playing"
                                                               : std::format("Testing, {:.0f}%, about {} s left", view.progress * 100.0f, view.seconds));
    }
    for (const auto& row : view.rows) {
        if (row.ms > 0) ui::text(std::format("{}: {:.2f} ms per real frame{}{}", row.name, row.ms, row.difference.empty() ? "" : ", ", row.difference));
        else ui::yellow(std::format("{}: {}", row.name, row.difference));
    }
    if (!view.rows.empty()) {
        ui::gray(std::format("Noise: {}{}", view.noise, view.noisy ? ", run it again in a steadier scene" : ""));
        ui::tooltip("How far the same settings are apart when measured twice. Smaller differences say nothing.");
    }
}

void drawXefgCredits() {
    ui::gray(std::format("XeFG by dlssg-to-xefg, {}", Build::Name()));
    ui::tooltip("By FakeMichau: github.com/FakeMichau/dlssg-to-xefg");
    if (options.stock) ui::yellow("Plain XeFG, without anything of dlssg-to-xefg");
    else ui::gray("Quality and performance don't represent original XeFG");
}
