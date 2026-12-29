#include "application/pipeline_stats.h"

#include "common/log.h"

#include <algorithm>

namespace {

double toMs(INT64 ticks) {
    static const double perMs = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return static_cast<double>(f.QuadPart) / 1000.0;
    }();
    return static_cast<double>(ticks) / perMs;
}

constexpr double kReportMs = 10'000.0;

}  // namespace

INT64 PipelineStats::now() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}

void PipelineStats::presented(INT64 submittedAt, bool ok) {
    const INT64 t = now();
    if (!period_.since) period_.since = t;
    ++(ok ? period_.shown : period_.failed);
    const INT64 latency = t - submittedAt;
    period_.latencySum += latency;
    period_.latencyMax = std::max(period_.latencyMax, latency);
    if (period_.lastPresent) period_.gapMax = std::max(period_.gapMax, t - period_.lastPresent);
    period_.lastPresent = t;
    const double ms = toMs(t - period_.since);
    if (ms < kReportMs) return;
    const unsigned total = period_.shown + period_.failed;
    logLine("juego %.1f fps, con datos %.1f, pantalla %.1f fps, descartados %u, sin sitio %u, rechazados %u, espera media %.2f ms, máxima %.2f, "
            "mayor hueco %.1f ms",
            submitted_.exchange(0) * 1000.0 / ms, withInputs_.exchange(0) * 1000.0 / ms, period_.shown * 1000.0 / ms, dropped_.exchange(0), skipped_.exchange(0),
            period_.failed, toMs(period_.latencySum) / total, toMs(period_.latencyMax), toMs(period_.gapMax));
    period_ = {t, t, 0, 0, 0, 0, 0};
}
