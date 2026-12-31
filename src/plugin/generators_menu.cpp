#include "plugin/generators_menu.h"

#include "adapters/fsr3/fsr3_interpolator.h"
#include "adapters/xefg/hudless.h"

#include <format>

// No tienen ajustes. Lo único que cambia lo que se ve es si el juego da la imagen sin interfaz: sin ella, la duplican.
void drawUiHandling(const char* generator) {
    if (isHudlessOffered() && isHudlessArriving()) {
        ui::gray("UI: kept still, from the game's image without UI");
        ui::tooltip("That image has to cross to the second GPU too, which adds some latency.");
        return;
    }
    ui::yellow("UI: may look doubled when the camera moves");
    ui::tooltip(isHudlessOffered() ? std::string("The game's image without UI isn't usable: the reason is in mgpu-xefg.log. XeFG handles this better.")
                                   : std::format("This game gives no image without UI, and {} needs it to keep the UI still. XeFG handles this better.", generator));
}

void drawFsr3Credits() {
    const std::string version = fsr3Version();
    ui::gray("AMD FSR " + (version.empty() ? "3" : version) + " frame generation");
    ui::tooltip("From the file that comes with OptiScaler.");
}

void drawHelixCredits() {
    ui::gray("HelixSR frame generation, by lonewolf0622");
    ui::tooltip("From the copy you installed. This plugin doesn't include it, and its author has nothing to do with this plugin.");
}
