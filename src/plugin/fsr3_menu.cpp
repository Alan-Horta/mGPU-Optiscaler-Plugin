#include "plugin/fsr3_menu.h"

#include "adapters/fsr3/fsr3_interpolator.h"
#include "adapters/xefg/hudless.h"

// No tiene ajustes. Lo único que cambia lo que se ve es si el juego da la imagen sin interfaz: sin ella, la duplica.
void drawFsr3Settings() {
    if (isHudlessOffered() && isHudlessArriving()) {
        ui::gray("UI: kept still, from the game's image without UI");
        ui::tooltip("That image has to cross to the second GPU too, which adds some latency.");
        return;
    }
    ui::yellow("UI: may look doubled when the camera moves");
    ui::tooltip(isHudlessOffered() ? "The game's image without UI isn't usable: the reason is in mgpu-xefg.log. XeFG handles this better."
                                   : "This game gives no image without UI, and FSR 3 needs it to keep the UI still. XeFG handles this better.");
}

void drawFsr3Credits() {
    const std::string version = fsr3Version();
    ui::gray("AMD FSR " + (version.empty() ? "3" : version) + " frame generation");
    ui::tooltip("From the file that comes with OptiScaler.");
}
