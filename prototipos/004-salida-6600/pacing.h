// Cuándo presentar cada par (generado, real). C++ puro: sin reloj propio ni D3D12.
// Tiempos en ms, todos en el mismo reloj.
#pragma once

#include <algorithm>

struct PacingPlan {
    bool showGenerated = false;
    double generatedAt = 0.0;
    double realAt = 0.0;
};

// El generado sale en (inicio del frame + retraso) y el real medio intervalo después. El
// retraso cubre lo que tarda el recorrido, así que sus variaciones no llegan a la pantalla.
class PacingPolicy {
public:
    static constexpr double kMarginMs = 1.5;       // copia al backbuffer y holgura
    static constexpr double kMaxRaiseMs = 1.0;     // por frame: un pico aislado no sube la latencia de golpe
    static constexpr double kMinFallMs = 0.02;     // por frame: baja sin que se note
    static constexpr double kFallGain = 0.01;      // más rápido cuanto más sobra
    static constexpr double kNearPeakMs = 0.3;     // tan cerca del retraso cuenta como pico
    static constexpr int kHoldFrames = 120;        // sin picos antes de empezar a bajar
    static constexpr int kExcessFrames = 4;        // seguidos con retraso muy de sobra
    static constexpr int kSustainedSkips = 8;
    static constexpr double kIntervalGain = 0.1;

    // source: inicio del frame en el juego. sourceInterval: desde el frame anterior del juego,
    // se haya mostrado o no; 0 si no se sabe. ready: cuándo terminó la GPU. now: cuándo se
    // decide. Si ready fuera la hora en que el presentador lo toma, mediría su propia espera
    // y el retraso se sostendría solo.
    PacingPlan plan(double source, double sourceInterval, double ready, double now) {
        const double gap = source - lastSource_;
        // Primer frame, o vuelta de una pausa: no hay con qué interpolar.
        const bool restart = !started_ || gap <= 0.0 || gap > 250.0 || (interval_ > 0.0 && gap > 4.0 * interval_);
        lastSource_ = source;
        const double need = ready - source + kMarginMs;
        if (restart) {
            started_ = true;
            interval_ = 0.0;  // se aprende otra vez: el ritmo pudo cambiar
            sincePeak_ = 0;
            excess_ = 0;
            delay_ = need;
            lastShown_ = std::max(now, source + delay_);
            return {false, 0.0, lastShown_};
        }
        // Un descarte suelto no es un juego más lento. Si la auxiliar no alcanza y se pierden
        // frames seguidos, el ritmo que se ve es el de los pares mostrados.
        skipped_ = gap > 1.5 * sourceInterval ? skipped_ + 1 : 0;
        const double seen = skipped_ > kSustainedSkips || sourceInterval <= 0.0 ? gap : sourceInterval;
        if (interval_ <= 0.0) interval_ = gap > 4.0 * sourceInterval ? gap : sourceInterval;
        else interval_ += kIntervalGain * (seen - interval_);
        // Si bajara enseguida, el siguiente pico normal lo volvería a subir y se vería.
        sincePeak_ = need >= delay_ - kNearPeakMs ? 0 : sincePeak_ + 1;
        // Con tanto retraso el presentador seguiría esperando cuando ya hay otro par listo, y
        // descartaría uno de cada dos: mejor un salto que quedarse a media velocidad.
        excess_ = delay_ - need > 0.5 * interval_ ? excess_ + 1 : 0;
        if (excess_ > kExcessFrames) delay_ = need;
        else if (need > delay_) delay_ += std::min(need - delay_, kMaxRaiseMs);
        else if (sincePeak_ > kHoldFrames) delay_ -= std::min(delay_ - need, std::max(kMinFallMs, kFallGain * (delay_ - need)));

        const double half = 0.5 * interval_;
        const double minGap = 0.75 * half;
        PacingPlan p;
        const double generated = std::max(source + delay_, lastShown_ + minGap);
        p.generatedAt = std::max(generated, now);
        p.realAt = generated + half;
        // Tarde: el generado le quitaría el sitio al real.
        p.showGenerated = p.realAt - p.generatedAt >= 0.5 * half;
        p.realAt = std::max(p.realAt, p.showGenerated ? p.generatedAt + minGap : now);
        lastShown_ = p.realAt;
        return p;
    }
    double delay() const { return delay_; }
    double interval() const { return interval_; }

private:
    bool started_ = false;
    int sincePeak_ = 0;
    int excess_ = 0;
    int skipped_ = 0;
    double lastSource_ = 0.0;
    double lastShown_ = 0.0;
    double interval_ = 0.0;
    double delay_ = 0.0;
};
