// Prueba corta para el menú: cuántos fps aguanta la GPU que genera con cada multiplicador. Mientras corre,
// elige cuántos frames generar y promedia lo que tarda la GPU; al terminar vuelve a lo elegido.
#pragma once

#include "domain/frame_packet.h"

#include <algorithm>
#include <array>
#include <mutex>

class LimitTest {
public:
    static constexpr unsigned kSettle = 10, kSamples = 60;  // frames reales por multiplicador

    // Parte del tiempo que se aprovecha: entre un frame y otro quedan huecos. Medido en la RX 6600: 125 fps
    // reales en 2x y 82 en 3x sin perder ninguno, contra 136 y 87 que saldrían sin esto. En otras GPUs es una estimación.
    static constexpr double kUsable = 0.92;

    // Si copiar tarda casi lo mismo que generar, generar más rápido ya no da más fps.
    static constexpr double kTie = 0.95;

    struct Status {
        unsigned testing = 0;                      // cuántos se generan ahora; 0 si no corre
        std::array<double, kMaxGenerated> ms{};    // por frame real, para 1, 2... generados; 0 si no se sabe
        std::array<bool, kMaxGenerated> byCopies{};  // lo que frena son las copias entre GPUs, no generar
        // fps reales que se aguantan sin perder frames, por lo que ocupa cada uno a la GPU que genera: generar o copiar.
        double realFps(unsigned generated) const { return ms[generated - 1] > 0 ? kUsable * 1000 / ms[generated - 1] : 0; }
    };

    // Desde el menú. Si ya corre, la detiene. most: hasta cuántos sabe generar el que está puesto.
    void toggle(unsigned most = kMaxGenerated) {
        std::lock_guard lock(mutex_);
        const unsigned next = status_.testing ? 0 : 1;
        status_ = {};
        status_.testing = next;
        most_ = most;
        restart();
    }
    // Lo medido es del generador de antes.
    void clear() {
        std::lock_guard lock(mutex_);
        status_ = {};
        restart();
    }
    Status read() const {
        std::lock_guard lock(mutex_);
        return status_;
    }

    // Desde el hilo que genera, en cada frame.
    unsigned wanted(unsigned chosen) const {
        std::lock_guard lock(mutex_);
        return status_.testing ? status_.testing : chosen;
    }
    // true cuando termina la prueba.
    bool observe(unsigned generated, double workMs, double copiesMs) {
        const double ms = std::max(workMs, copiesMs);
        std::lock_guard lock(mutex_);
        if (!status_.testing || generated != status_.testing || ms <= 0 || ++frames_ <= kSettle) return false;
        sum_ += ms;
        work_ += workMs;
        copies_ += copiesMs;
        if (frames_ < kSettle + kSamples) return false;
        status_.ms[status_.testing - 1] = sum_ / kSamples;
        status_.byCopies[status_.testing - 1] = copies_ >= kTie * work_;
        status_.testing = status_.testing < most_ ? status_.testing + 1 : 0;
        restart();
        return !status_.testing;
    }

private:
    void restart() {
        frames_ = 0;
        sum_ = work_ = copies_ = 0;
    }

    mutable std::mutex mutex_;
    Status status_;
    unsigned most_ = kMaxGenerated;
    unsigned frames_ = 0;
    double sum_ = 0, work_ = 0, copies_ = 0;
};
