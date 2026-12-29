#include "application/pipeline_stats.h"

#include "common/clock.h"
#include "common/log.h"

#include <algorithm>
#include <cmath>

void PipelineStats::presented(double submittedAt, bool generated, bool ok) {
    const double t = nowMs();
    if (!period_.since) period_.since = t;
    ++(!ok ? period_.failed : generated ? period_.generated : period_.real);
    if (!generated) {
        const double latency = t - submittedAt;
        period_.latencySum += latency;
        period_.latencyMax = std::max(period_.latencyMax, latency);
    }
    if (period_.lastPresent) {
        const double gap = t - period_.lastPresent;
        period_.gapMax = std::max(period_.gapMax, gap);
        period_.gapSum += gap;
        period_.gapSquares += gap * gap;
        ++period_.gaps;
    }
    period_.lastPresent = t;
    const double ms = t - period_.since;
    if (ms < 10'000 || generated) return;
    const double mean = period_.gapSum / period_.gaps;
    logLine("juego %.1f fps, con datos %.1f, pantalla %.1f fps (%.1f generados), descartados %u, sin sitio %u, rechazados %u, "
            "generado listo a los %.2f ms, espera media %.2f ms, máxima %.2f, separación %.2f ms, desviación %.2f, mayor hueco %.1f",
            submitted_.exchange(0) * 1000.0 / ms, withInputs_.exchange(0) * 1000.0 / ms, (period_.real + period_.generated) * 1000.0 / ms,
            period_.generated * 1000.0 / ms, dropped_.exchange(0), skipped_.exchange(0), period_.failed,
            period_.readySum / std::max(1u, period_.generated), period_.latencySum / std::max(1u, period_.real + period_.failed), period_.latencyMax, mean,
            std::sqrt(std::max(0.0, period_.gapSquares / period_.gaps - mean * mean)), period_.gapMax);
    period_ = {};
    period_.since = period_.lastPresent = t;
}
