// Cada cuánto debe presentar el juego cuando la salida va más lenta: VSync, o un limitador de fps que frena
// la pantalla. Sin esto el juego manda frames de más y hay que tirarlos, y cada uno es un salto.
// C++ puro: los tiempos entran y salen en milisegundos.
//
// No pregunta los Hz: mide cuánto tarda la salida por imagen y deja al juego apenas por debajo. Luego lo
// suelta poco a poco para ver si la salida ya da más; si no, vuelve a medir. Que la GPU no alcance a generar
// es otra cosa, y ahí sí se descarta.
#pragma once

#include <algorithm>

class OutputGovernor {
public:
    struct Shown {
        double at = 0;        // cuándo salió el frame real
        unsigned images = 2;  // con sus generados
        double step = 0;      // distancia planeada entre imágenes
        double late = 0;      // cuánto después de lo planeado tuvo su turno el real
        double blocked = 0;   // de todo el frame, cuánto se esperó a la salida
        double game = 0;      // cada cuánto entrega el juego
    };

    void observe(const Shown& s) {
        const double cycle = last_ > 0 ? s.at - last_ : 0;
        last_ = s.at;
        if (cycle <= 0) return;
        // Más lento que cualquier pantalla: es una ventana tapada o una pausa, no una velocidad que seguir.
        if (cycle > s.images * kSlowestImage) return pause();
        if (s.late > s.step * kLate && s.blocked > cycle * kBlocked) {
            calm_ = 0;
            // Dos seguidos: uno solo puede ser un tirón.
            if (++bound_ >= 2) perImage_ = std::max(perImage_, std::min(cycle, s.game * kMost) / s.images * (1 + kAir));
            return;
        }
        bound_ = 0;
        if (perImage_ <= 0) return;
        calm_ += cycle;
        perImage_ *= std::max(1 - cycle * kProbe * (1 << std::min(static_cast<int>(calm_ / kPatience), 8)), kFastest);
        if (perImage_ * s.images < s.game * kUseless) perImage_ = 0;  // el juego ya va más lento por su cuenta
    }
    // El último frame no llevó generados: no hay medida que continuar. Si se repite, el freno se va solo.
    void pause() {
        last_ = 0;
        bound_ = 0;
        perImage_ *= kForget;
        if (perImage_ < kNothing) perImage_ = 0;
    }
    void reset() { *this = {}; }

    // Mínimo entre frames del juego; 0 si no hay que frenarlo.
    double interval(unsigned images) const { return std::min(perImage_ * images, kMostFrame); }

private:
    static constexpr double kLate = 0.25;     // en partes del paso
    static constexpr double kBlocked = 0.4;   // en partes del frame
    static constexpr double kAir = 0.01;      // para que lo atrasado se recupere
    static constexpr double kMost = 2;        // un tirón largo no es la velocidad de la salida
    static constexpr double kSlowestImage = 50;
    static constexpr double kMostFrame = 80;  // PacingPolicy no planea con frames de más de 100
    static constexpr double kProbe = 7e-6;    // cuánto suelta por milisegundo
    static constexpr double kPatience = 1000; // cada tanto sin estorbo, suelta el doble de rápido
    static constexpr double kFastest = 0.95;  // por frame
    static constexpr double kUseless = 0.9;
    static constexpr double kForget = 0.9;
    static constexpr double kNothing = 1;     // ninguna pantalla va a 1000 Hz

    double last_ = 0, perImage_ = 0, calm_ = 0;
    int bound_ = 0;
};
