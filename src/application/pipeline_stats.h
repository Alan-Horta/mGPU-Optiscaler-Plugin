// Cuenta los frames: cada segundo da un resumen para el menú y cada 10 escribe uno en el registro.
#pragma once

#include "domain/overload_detector.h"

#include <atomic>
#include <functional>

struct PipelineSummary {
    double gameFps = 0, inputsFps = 0, screenFps = 0, generatedFps = 0;
    unsigned dropped = 0, skipped = 0, failed = 0;
    double readyMs = 0;                       // del Present del juego a tener listo el primer generado
    double latencyMs = 0, latencyMaxMs = 0;  // del Present del juego a presentar su frame
    double gapMs = 0, gapDeviationMs = 0, gapMaxMs = 0;
    double suggestedCap = 0;  // fps a los que limitar el juego; 0 si la salida alcanza
};
using SummaryListener = std::function<void(const PipelineSummary&)>;

class PipelineStats {
public:
    explicit PipelineStats(SummaryListener everySecond) : everySecond_(std::move(everySecond)) {}

    // Desde cualquier hilo.
    void submitted() { ++totals_.submitted; }
    void sentInputs() { ++totals_.withInputs; }
    void skipped() { ++totals_.skipped; }
    void dropped(unsigned frames) { totals_.dropped += frames; }

    // Solo el hilo que presenta, o con él parado.
    void restart();
    void generatedReady(double afterMs);  // desde que lo entregó el juego
    void presented(double submittedAt, bool generated, bool ok);

private:
    struct Totals {
        std::atomic<unsigned> submitted = 0, withInputs = 0, skipped = 0, dropped = 0;
    };
    struct Period {
        double since = 0, lastPresent = 0, latencySum = 0, readySum = 0, latencyMax = 0, gapMax = 0, gapSum = 0, gapSquares = 0;
        unsigned real = 0, generated = 0, ready = 0, failed = 0, gaps = 0;
        unsigned submitted = 0, withInputs = 0, skipped = 0, dropped = 0;  // los totales al empezar

        void add(double now, double submittedAt, bool wasGenerated, bool ok);
        PipelineSummary close(double now, const Totals& totals);  // y empieza el siguiente
    };
    Totals totals_;
    Period second_, log_;
    OverloadDetector overload_;
    const SummaryListener everySecond_;
};
