// Si la salida no alcanza al juego: no un tirón, sino pérdidas seguidas durante varios segundos.
// C++ puro.
#pragma once

#include <algorithm>
#include <cmath>

class OverloadDetector {
public:
    // Una vez por segundo. real: frames por segundo del juego; lost: los que no salieron en ese segundo.
    void observe(double real, double lost) {
        const bool losing = real > 0 && lost > real * kTolerated;
        streak_ = losing == overloaded_ ? 0 : streak_ + 1;
        if (streak_ >= kSeconds) {
            overloaded_ = losing;
            streak_ = 0;
        }
        // Lo que sí salió, con algo de aire y en múltiplos de 5.
        if (losing) cap_ = std::max(5.0, std::floor((real - std::min(lost, real)) * kHeadroom / 5) * 5);
    }

    bool overloaded() const { return overloaded_; }
    // A cuántos fps limitar el juego. Solo si está rebasada.
    double suggestedCap() const { return overloaded_ ? cap_ : 0; }

private:
    static constexpr double kTolerated = 0.03;
    static constexpr double kHeadroom = 0.95;
    static constexpr int kSeconds = 3;

    bool overloaded_ = false;
    int streak_ = 0;
    double cap_ = 0;
};
