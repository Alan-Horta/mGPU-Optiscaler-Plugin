// Lo que dlssg-to-xefg le cuenta a su pestaña pasa antes por aquí. Su Plugin::Report se renombra en CMakeLists.txt.
#include "adapters/xefg/reporte.h"

#include "Log.h"
#include "Plugin.h"

#include <mutex>

namespace {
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

void Report(const Status& status) {
    repeated = !status.problem.empty();
    if (repeated) Log::Counted("info", "not generating: " + status.problem);
    {
        std::lock_guard lock(lastMutex);
        last = status;
    }
    xefgReport(status);
}
}  // namespace Plugin
