#include "application/pipeline_stats.h"

#include "common/clock.h"
#include "common/log.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

void writeLog(const PipelineSummary& s) {
    logLine("juego %.1f fps, con datos %.1f, pantalla %.1f fps (%.1f generados), descartados %u, sin sitio %u, rechazados %u, "
            "generado listo a los %.2f ms, espera media %.2f ms, máxima %.2f, separación %.2f ms, desviación %.2f, mayor hueco %.1f",
            s.gameFps, s.inputsFps, s.screenFps, s.generatedFps, s.dropped, s.skipped, s.failed, s.readyMs, s.latencyMs, s.latencyMaxMs, s.gapMs,
            s.gapDeviationMs, s.gapMaxMs);
}

}  // namespace

void PipelineStats::Period::add(double now, double submittedAt, bool wasGenerated, bool ok) {
    if (!since) since = now;
    ++(!ok ? failed : wasGenerated ? generated : real);
    if (!wasGenerated) {
        const double latency = now - submittedAt;
        latencySum += latency;
        latencyMax = std::max(latencyMax, latency);
    }
    if (lastPresent) {
        const double gap = now - lastPresent;
        gapMax = std::max(gapMax, gap);
        gapSum += gap;
        gapSquares += gap * gap;
        ++gaps;
    }
    lastPresent = now;
}

PipelineSummary PipelineStats::Period::close(double now, const Totals& totals) {
    const double perSecond = 1000.0 / (now - since);
    const auto advance = [](unsigned& from, const std::atomic<unsigned>& total) {
        const unsigned now = total;  // una sola lectura: el juego puede sumar mientras
        return now - std::exchange(from, now);
    };
    Period next;
    next.submitted = submitted;
    next.withInputs = withInputs;
    next.skipped = skipped;
    next.dropped = dropped;
    next.since = next.lastPresent = now;

    PipelineSummary s;
    s.gameFps = advance(next.submitted, totals.submitted) * perSecond;
    s.inputsFps = advance(next.withInputs, totals.withInputs) * perSecond;
    s.skipped = advance(next.skipped, totals.skipped);
    s.dropped = advance(next.dropped, totals.dropped);
    s.screenFps = (real + generated) * perSecond;
    s.generatedFps = generated * perSecond;
    s.failed = failed;
    s.readyMs = readySum / std::max(1u, ready);
    s.latencyMs = latencySum / std::max(1u, real + failed);
    s.latencyMaxMs = latencyMax;
    s.gapMs = gapSum / std::max(1u, gaps);
    s.gapDeviationMs = std::sqrt(std::max(0.0, gapSquares / std::max(1u, gaps) - s.gapMs * s.gapMs));
    s.gapMaxMs = gapMax;
    *this = next;
    return s;
}

void PipelineStats::restart() {
    overload_ = {};
    for (Period* p : {&second_, &log_}) {
        *p = {};
        p->submitted = totals_.submitted;
        p->withInputs = totals_.withInputs;
        p->skipped = totals_.skipped;
        p->dropped = totals_.dropped;
    }
}

void PipelineStats::generatedReady(double afterMs) {
    for (Period* p : {&second_, &log_}) {
        p->readySum += afterMs;
        ++p->ready;
    }
}

void PipelineStats::presented(double submittedAt, bool generated, bool ok) {
    const double now = nowMs();
    second_.add(now, submittedAt, generated, ok);
    log_.add(now, submittedAt, generated, ok);
    if (generated) return;  // los pares no se parten entre dos resúmenes
    if (now - second_.since >= 1'000) {
        const double seconds = (now - second_.since) / 1000;
        PipelineSummary s = second_.close(now, totals_);
        // Sin generar, perder es normal: en los menús el juego va a más fps de los que caben.
        const double real = s.inputsFps > 0 ? s.gameFps : 0;
        const bool before = overload_.overloaded();
        overload_.observe(real, (s.dropped + s.skipped + s.failed) / seconds);
        s.suggestedCap = overload_.suggestedCap();
        if (overload_.overloaded() != before) logLine(before ? "la salida vuelve a alcanzar al juego" : "la salida no alcanza al juego; límite sugerido %.0f fps", s.suggestedCap);
        if (everySecond_) everySecond_(s);
    }
    if (now - log_.since >= 10'000) writeLog(log_.close(now, totals_));
}
