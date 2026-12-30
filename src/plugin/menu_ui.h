// El menú de OptiScaler (terceros/dlssg-to-xefg/src/optiscaler_plugin.h), para las partes de nuestra pestaña.
// Se dibuja en el hilo del Present del juego: aquí solo se copian datos ya calculados.
#pragma once

#include "optiscaler_plugin.h"

#include <string>

namespace ui {

inline const OptiPluginApi* menu = nullptr;  // los pone OptiPluginInit, antes de dibujar nada
inline OptiPlugin* self = nullptr;

inline void text(const std::string& t) { menu->Text(t.c_str()); }
inline void gray(const std::string& t) { menu->TextDisabled(t.c_str()); }
inline void green(const std::string& t) { menu->TextColored(0.45f, 0.85f, 0.45f, 1.0f, t.c_str()); }
inline void yellow(const std::string& t) { menu->TextColored(1.0f, 0.8f, 0.3f, 1.0f, t.c_str()); }
inline void red(const std::string& t) { menu->TextColored(1.0f, 0.4f, 0.35f, 1.0f, t.c_str()); }
inline void tooltip(const std::string& t) { menu->ItemTooltip(t.c_str()); }

}  // namespace ui
