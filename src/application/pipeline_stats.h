// Cuenta los frames y cada 10 segundos escribe un resumen en el registro.
#pragma once

#include <atomic>

class PipelineStats {
public:
    // Desde cualquier hilo.
    void submitted() { ++submitted_; }
    void sentInputs() { ++withInputs_; }
    void skipped() { ++skipped_; }
    void dropped(unsigned frames) { dropped_ += frames; }

    // Solo el hilo que presenta, o con él parado.
    void restart() { period_ = {}; }
    void generatedReady(double afterMs) { period_.readySum += afterMs; }  // desde que lo entregó el juego
    void presented(double submittedAt, bool generated, bool ok);

private:
    struct Period {
        double since = 0, lastPresent = 0, latencySum = 0, readySum = 0, latencyMax = 0, gapMax = 0, gapSum = 0, gapSquares = 0;
        unsigned real = 0, generated = 0, failed = 0, gaps = 0;
    };
    std::atomic<unsigned> submitted_ = 0, withInputs_ = 0, skipped_ = 0, dropped_ = 0;
    Period period_;
};
