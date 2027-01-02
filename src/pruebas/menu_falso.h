// Hace del menú de OptiScaler: dibuja las pestañas del plugin en cada Present y va pulsando controles.
// Recorre los ajustes, lanza la prueba de velocidad de dlssg-to-xefg o solo lo dibuja, según Mode.
#pragma once

#include "pruebas/comun.h"

#include "optiscaler_plugin.h"

#include <chrono>
#include <cstring>
#include <map>
#include <string>
#include <vector>

struct OptiPlugin {};

class FakeMenu {
public:
    enum class Mode { Settings, SpeedTest, LimitTest, Still };
    void load(HMODULE dll, Mode mode, int multiplier, bool lowLatency, int network, int generator, bool experimental) {
        saved_["MonitorOnGameGpu"] = experimental;
        saved_["Multiplier"] = multiplier;
        saved_["LowLatency"] = lowLatency;
        saved_["NetworkDetail"] = network;
        saved_["Generator"] = generator;
        const auto init = reinterpret_cast<PFN_OptiPluginInit>(reinterpret_cast<void*>(GetProcAddress(dll, OPTI_PLUGIN_INIT_NAME)));
        if (!init) throw std::runtime_error("el plugin no exporta " OPTI_PLUGIN_INIT_NAME);
        if (mode == Mode::Settings) actions_ = settings();
        if (mode == Mode::SpeedTest) actions_ = {{"Show advanced", 1}, {"Test speedups", 0}};
        if (mode == Mode::LimitTest) actions_ = {{"Test FG limit", 0}};
        api_ = makeApi();
        if (!init(&api_, &plugin_)) throw std::runtime_error("el plugin no quiso el menú");
        std::printf("pestañas:");
        for (const Tab& t : tabs_) std::printf(" [%s]", t.name.c_str());
        std::printf("\n");
    }

    void draw(double t) {
        if (tabs_.empty() || t < 4.0) return;  // primero que genere
        // Una acción cada segundo y medio; la siguiente no llega hasta que el control la recoge.
        if (!pending_ && next_ < actions_.size() && t >= 4.0 + 1.5 * static_cast<double>(next_)) pending_ = &actions_[next_++];
        const Action* const before = pending_;
        text_.clear();
        for (const Tab& tab : tabs_) {
            disabled_ = false;
            tab.draw(tab.userData);
        }
        if (before && !pending_) std::printf("%5.1f s  %s = %d\n", t, before->label, before->value);
        else if (before && ++ignored_ > 60) {
            std::printf("%5.1f s  %s = %d: no disponible\n", t, before->label, before->value);
            pending_ = nullptr;
        }
        if (!pending_) ignored_ = 0;
    }

    // Las pestañas tal como están, sin pulsar nada.
    void show() {
        text_.clear();
        for (const Tab& tab : tabs_) tab.draw(tab.userData);
        print();
    }
    void print() const {
        for (const std::string& line : text_) std::printf("  | %s\n", line.c_str());
        for (const auto& [key, value] : saved_) std::printf("  guardado: %s = %d\n", key.c_str(), value);
    }

private:
    struct Tab {
        std::string name;
        OptiDrawTabFn draw;
        void* userData;
    };
    struct Action {
        const char* label;
        int value;
    };
    static std::vector<Action> settings() {
        return {{"Generator", 1}, {"Multiplier", 3}, {"Generator", 0}, {"Multiplier", 1}, {"Multiplier", 0}, {"Multiplier", 1}, {"Low latency", 1}, {"Low latency", 0},
                {"Network resolution", 1}, {"Network resolution", 2}, {"Network resolution", 3}, {"Low latency", 1}, {"Network resolution", 0}, {"Low latency", 0},
                {"UI interpolation", 0}, {"UI interpolation", 1},
                {"Show advanced", 1}, {"Variant", 0}, {"Variant", 2}, {"Variant", 1}, {"Cleaner UI strength", 0}, {"Cleaner UI strength", 100},
                {"Show what Cleaner UI finds", 1}, {"Show what Cleaner UI finds", 0}, {"Debug lines", 1}, {"Debug lines", 0}, {"UI interpolation", 0}, {"Show experimental", 1}, {"Monitor on the game's GPU", 0}, {"Monitor on the game's GPU", 1}};
    }
    static bool wants(const char* label) { return pending_ && !disabled_ && !std::strcmp(pending_->label, label); }
    static int take() {
        const int value = pending_->value;
        pending_ = nullptr;
        return value;
    }

    static OptiPluginApi makeApi() {
        OptiPluginApi a{};
        a.size = sizeof(a);
        a.version = OPTI_PLUGIN_API_VERSION;
        a.RegisterTab = [](OptiPlugin*, const char* name, const char*, OptiDrawTabFn draw, void* data) {
            tabs_.push_back({name, draw, data});
            return true;
        };
        a.Section = [](const char* title) { text_.push_back(std::string("== ") + title); };
        a.Separator = a.SameLine = a.Spacing = [] {};
        a.Disabled = [](bool d) { disabled_ = d; };
        a.ItemTooltip = [](const char*) {};
        a.ItemDeactivatedAfterEdit = [] { return false; };
        a.Text = a.TextDisabled = [](const char* t) { text_.emplace_back(t); };
        a.TextColored = [](float, float, float, float, const char* t) { text_.emplace_back(t); };
        a.Button = [](const char* label) { return wants(label) && (take(), true); };
        a.Checkbox = [](const char* label, bool* value) {
            if (!wants(label)) return false;
            *value = take() != 0;
            return true;
        };
        a.SliderInt = [](const char* label, int32_t* value, int32_t, int32_t, const char*) {
            if (!wants(label)) return false;
            *value = take();
            return true;
        };
        a.Combo = [](const char* label, int32_t* current, const char* const*, int32_t count, const bool* off) {
            if (!wants(label) || pending_->value >= count || (off && off[pending_->value])) return false;
            *current = take();
            return true;
        };
        a.IsMenuOpen = [] { return true; };
        a.GetBool = [](OptiPlugin*, const char* key, bool byDefault) { return saved_.contains(key) ? saved_[key] != 0 : byDefault; };
        a.GetInt = [](OptiPlugin*, const char* key, int32_t byDefault) { return saved_.contains(key) ? saved_[key] : byDefault; };
        a.SetBool = [](OptiPlugin*, const char* key, bool v) { saved_[key] = v; };
        a.SetInt = [](OptiPlugin*, const char* key, int32_t v) { saved_[key] = v; };
        return a;
    }

    // La API es de funciones sueltas: el estado tiene que ser de todos. Todo pasa en el hilo que presenta.
    static inline std::vector<Tab> tabs_;
    static inline std::vector<std::string> text_;
    static inline std::map<std::string, int> saved_;
    static inline const Action* pending_ = nullptr;
    static inline bool disabled_ = false;
    std::vector<Action> actions_;
    std::size_t next_ = 0;
    int ignored_ = 0;
    OptiPluginApi api_{};
    OptiPlugin plugin_;
};
