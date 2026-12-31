// Lo que dlssg-to-xefg le cuenta a su pestaña pasa antes por aquí. Su Plugin::Report se renombra en CMakeLists.txt.
#include "adapters/xefg/reporte.h"

#include "Log.h"
#include "Plugin.h"

#include <mutex>
#include <string>

namespace {
// Reset se lo ponemos nosotros cuando falta el frame anterior (setParameters), no el juego.
std::string inOurTerms(const std::string& problem) {
    return problem == "the game asked for a new start (DLSSG.Reset)" ? "the real frame before this one is missing: it's the first one, or that one was dropped" : problem;
}

thread_local bool repeated = false;
std::mutex lastMutex;
Plugin::Status last;
}

bool lastWasRepeated() { return repeated; }
Plugin::Status latestReport() {
    std::lock_guard lock(lastMutex);
    return last;
}

namespace Plugin {
void xefgReport(const Status& status);

void Report(const Status& given) {
    Status status = given;
    status.problem = inOurTerms(given.problem);
    repeated = !status.problem.empty();
    if (repeated) Log::Counted("info", "not generating: " + status.problem);
    {
        std::lock_guard lock(lastMutex);
        last = status;
    }
    xefgReport(status);
}
}  // namespace Plugin
