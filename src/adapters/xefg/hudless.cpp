#include "adapters/xefg/hudless.h"

#include "Plugin.h"

#include <atomic>

namespace {
std::atomic<unsigned> missing{0};  // seguidos; lo escribe el hilo que genera y lo lee el menú
}

// Se queda encendido aunque falte en algún frame. dlssg-to-xefg lo escribía él, con lo que recibe; se le quitó
// (terceros/parches/0003-hudless-aparte.patch) porque solo vería la que ya cruzó.
void hudlessOffered() { Plugin::hudlessProvided = true; }
bool isHudlessOffered() { return Plugin::hudlessProvided; }
bool wantsHudless() { return Plugin::hudlessProvided && !Plugin::options.uiInterpolation; }
void hudlessArrived(bool arrived) { missing = arrived ? 0 : missing + 1; }
bool isHudlessArriving() { return missing < 60; }
