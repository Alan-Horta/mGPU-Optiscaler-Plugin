// La parte del menú que es del generador XeFG. menu.cpp decide dónde va; otro generador traería la suya.
#pragma once

#include "plugin/menu_ui.h"

#include <string>

// Lee los ajustes guardados. false si dlssg-to-xefg no aceptó el menú.
bool loadXefgSettings(const OptiPluginApi* api, OptiPlugin* plugin);

// Por qué no genera, en palabras para el usuario; vacío si no se sabe o si va bien.
std::string xefgProblem();
// Lo que se toca al jugar.
void drawXefgSettings();
// Lo que solo sirve para probar o buscar un problema.
void drawXefgAdvanced();
void drawXefgDetails();
void drawXefgSpeedTest();
// Quién lo hizo y qué versión es.
void drawXefgCredits();
