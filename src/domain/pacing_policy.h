// Cuándo mostrar el frame generado y el real para que todos queden a la misma distancia.
// C++ puro: los tiempos entran y salen en milisegundos.
//
// El generado va media distancia entre frames del juego después del último real, y el real, media
// después del generado. Se deja un margen para que un frame que tarda un poco más no llegue tarde;
// el margen crece con la variación que se mida y se corrige despacio, sin saltos.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

class PacingPolicy {
public:
    struct Plan {
        double generatedAt = 0, realAt = 0;
    };

    // Con cada frame, se genere o no: cuándo lo entregó el juego y qué número le toca. Los que se
    // perdieron entre dos también cuentan: si no, perder uno parecería que el juego va a la mitad, se
    // esperaría el doble y se perdería el siguiente.
    void observe(double submittedAt, std::uint64_t seq) {
        if (submitted_ && seq > seq_) {
            const double gap = (submittedAt - *submitted_) / static_cast<double>(seq - seq_);
            // Un tirón aislado mueve poco el promedio; un cambio de fps de verdad lo alcanza en medio segundo.
            interval_ = interval_ ? *interval_ + kFollow * (std::clamp(gap, *interval_ * 0.5, *interval_ * 2) - *interval_) : gap;
        }
        submitted_ = submittedAt;
        seq_ = seq;
    }

    // Vacío si todavía no se sabe a qué ritmo va el juego. ready: cuándo quedó
    // listo el generado de verdad, aunque se mire después: de ahí sale cuánta espera sobra.
    std::optional<Plan> next(double ready) {
        if (!interval_ || *interval_ > kSlowest) return std::nullopt;
        const double half = *interval_ / 2;
        double at = ready + margin(half);
        if (real_ && ready - *real_ < *interval_ * 2) {
            const double due = *real_ + half;
            const double slack = due - ready;
            variation_ += kFollow * (std::abs(slack - slack_.value_or(slack)) - variation_);
            slack_ = slack;
            const double step = std::clamp((slack - margin(half)) * kFollow, -half * kMaxStep, half * (slack > half ? kCatchUp : kMaxStep));
            at = std::max(ready, due - step);
        } else {
            slack_.reset();
        }
        real_ = at + half;
        return Plan{at, *real_};
    }

    // El frame anterior no llevó generado: no hay ritmo que continuar.
    void restart() { real_.reset(); }

private:
    static constexpr double kFollow = 0.1;    // qué tan rápido sigue los cambios
    static constexpr double kMaxStep = 0.05;  // corrección máxima por frame, en parte de la distancia
    static constexpr double kCatchUp = 0.35;  // la misma, si sobra más de media distancia: el juego aceleró
    static constexpr double kSlowest = 100;   // por debajo de 10 fps no se genera

    double margin(double half) const { return std::clamp(variation_ * 2, 0.5, std::max(0.5, half / 2)); }

    std::optional<double> submitted_, interval_, real_, slack_;
    std::uint64_t seq_ = 0;
    double variation_ = 0.5;
};
