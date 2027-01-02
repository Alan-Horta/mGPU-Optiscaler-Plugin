#include "plugin/experimental_menu.h"

#include "common/log.h"
#include "plugin/assembly.h"

#include <optional>

namespace {

using ui::menu;
using ui::self;

constexpr char kMonitorKey[] = "MonitorOnGameGpu";

void drawWhatHappens(const GameGpuMonitor& m) {
    const bool allowed = m.allowed;
    switch (m.monitor) {
        case MonitorPlace::SecondGpu:
            ui::green("The monitor is on the second GPU: that's the best option");
            if (allowed) ui::gray("This option does nothing while it stays there.");
            return;  // encenderla o apagarla no cambia nada: no hay que reiniciar
        case MonitorPlace::GameGpu:
            if (m.applied && !statusBoard().read().problem.empty()) ui::red("On, but it couldn't start: see Status, above");
            else if (m.applied) ui::green("In use: the monitor is on the game's GPU");
            else ui::yellow("The monitor is on the game's GPU: nothing is generated with this off");
            break;
        case MonitorPlace::Unknown: break;
    }
    if (allowed != m.applied) ui::yellow("Save Settings and restart the game to apply");
}

}  // namespace

void drawExperimental() {
    GameGpuMonitor& m = gameGpuMonitor();
    menu->Section("Experimental");
    // Se abre sola si le sirve a este equipo; lo que el usuario elija manda. No se guarda.
    static std::optional<bool> chosen;
    bool show = chosen.value_or(m.allowed || m.monitor == MonitorPlace::GameGpu);
    if (menu->Checkbox("Show experimental", &show)) chosen = show;
    ui::tooltip("Options that are off by default, with their downsides.");
    if (!show) return;

    ui::text("For laptops and PCs where the monitor can't be connected to the second GPU. Generated frames travel back to the game's GPU, which shows them.");
    bool on = m.allowed;
    if (menu->Checkbox("Monitor on the game's GPU", &on)) {
        m.allowed = on;
        menu->SetBool(self, kMonitorKey, on);
        logLine("experimental, monitor on the game's GPU: %s", on ? "yes" : "no");
    }
    ui::tooltip("With this on, the plugin checks where the monitor is when the game starts, and only uses this mode if it has to.");
    drawWhatHappens(m);

    menu->Separator();
    ui::text("What it costs:");
    ui::yellow("- Uses more memory, on the game's GPU and in the system");
    ui::yellow("- Adds latency");
    ui::yellow("- Lowers the game's fps, more with higher multipliers");
    ui::yellow("- Frame pacing can be less even");

    menu->Separator();
    ui::text("Better: connect the monitor to the second GPU and leave this off.");
    ui::text("On a laptop, try its other video ports: some are wired to the other GPU. Also check whether it has a MUX switch or a hybrid graphics mode, in the BIOS or in the maker's app.");
}

void loadExperimental() {
    GameGpuMonitor& m = gameGpuMonitor();
    m.allowed = m.applied = menu->GetBool(self, kMonitorKey, false);
    if (m.allowed) logLine("experimental, monitor on the game's GPU: yes");
}
