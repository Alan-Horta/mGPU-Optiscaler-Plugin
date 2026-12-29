// Cuenta los frames y cada 10 segundos escribe un resumen en el registro.
#pragma once

#include <windows.h>

#include <atomic>

class PipelineStats {
public:
    static INT64 now();

    // Desde cualquier hilo.
    void submitted() { ++submitted_; }
    void sentInputs() { ++withInputs_; }
    void skipped() { ++skipped_; }
    void dropped(unsigned frames) { dropped_ += frames; }

    // Solo el hilo que presenta, o con él parado.
    void restart() { period_ = {}; }
    void presented(INT64 submittedAt, bool ok);

private:
    struct Period {
        INT64 since = 0, lastPresent = 0, latencySum = 0, latencyMax = 0, gapMax = 0;
        unsigned shown = 0, failed = 0;
    };
    std::atomic<unsigned> submitted_ = 0, withInputs_ = 0, skipped_ = 0, dropped_ = 0;
    Period period_;
};
