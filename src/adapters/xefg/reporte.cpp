// Lo que dlssg-to-xefg le cuenta a su pestaña pasa antes por aquí. Su Plugin::Report se renombra en CMakeLists.txt.
#include "adapters/xefg/reporte.h"

#include "Log.h"
#include "Plugin.h"

namespace {
thread_local bool repeated = false;
}

bool lastWasRepeated() { return repeated; }

namespace Plugin {
void xefgReport(const Status& status);

void Report(const Status& status) {
    repeated = !status.problem.empty();
    if (repeated) Log::Counted("info", "sin generar: " + status.problem);
    xefgReport(status);
}
}  // namespace Plugin
