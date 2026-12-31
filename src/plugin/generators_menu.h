// La parte del menú que es de los generadores que no son XeFG. menu.cpp decide dónde va.
#pragma once

#include "plugin/menu_ui.h"

// Lo que se toca, o se debe saber, al jugar. Vale para FSR 3 y HelixSR.
void drawUiHandling(const char* generator);
// Quién lo hizo y qué versión es.
void drawFsr3Credits();
void drawHelixCredits();
