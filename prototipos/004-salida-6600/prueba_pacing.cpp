// Prueba del pacer con reloj falso, sin GPU.
#include "pacing.h"

#include <cstdio>
#include <vector>

namespace {

int failures = 0;
void expect(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "ok   " : "FALLA", what);
    failures += !ok;
}

struct Result {
    double minGap = 1e9, maxGap = 0.0, lastDelay = 0.0;
    int generated = 0, realOnly = 0, dropped = 0;
    bool ordered = true, early = false;
};

// Simula el presentador del prototipo: cuando queda libre toma el par listo más nuevo y
// descarta los anteriores. startBusy: hasta cuándo está ocupado al arrancar.
template <class Source, class Travel>
Result simulate(int frames, int settle, Source source, Travel travel, double startBusy = -1e9) {
    PacingPolicy pacing;
    Result r;
    double shown = -1e9, free = startBusy;
    int measured = 0;
    const auto show = [&](double at) {
        if (measured) {
            r.minGap = std::min(r.minGap, at - shown);
            r.maxGap = std::max(r.maxGap, at - shown);
        }
        r.ordered &= at > shown;
        shown = free = at;
    };
    const auto readyAt = [&](int i) { return source(i) + travel(i); };
    for (int i = 0; i < frames; ++i) {
        if (source(i) < 0.0) continue;  // frame que nunca llegó
        const double now = std::max(readyAt(i), free);
        int newest = i;
        for (int k = i + 1; k < frames && k < i + 8; ++k) {
            if (source(k) >= 0.0 && readyAt(k) <= now) newest = k;
        }
        r.dropped += newest - i;
        i = newest;
        const double before = i > 0 && source(i - 1) >= 0.0 ? source(i) - source(i - 1) : 0.0;
        const PacingPlan p = pacing.plan(source(i), before, readyAt(i), now);
        r.early |= p.realAt < now || (p.showGenerated && p.generatedAt < now);
        measured = i > settle;
        if (p.showGenerated) show(p.generatedAt);
        show(p.realAt);
        ++(p.showGenerated ? r.generated : r.realOnly);
    }
    r.lastDelay = pacing.delay();
    return r;
}

double noise(int i) { return static_cast<double>((i * 7919 + 13) % 101) / 100.0; }  // 0 a 1, repetible

}  // namespace

int main() {
    constexpr double period = 1000.0 / 60.0;
    const auto steady = [](int i) { return i * period; };

    Result r = simulate(600, 10, steady, [](int) { return 14.0; });
    expect(r.ordered && !r.early, "fijo: en orden y nunca antes de estar listo");
    expect(r.minGap > 8.2 && r.maxGap < 8.5, "fijo: 8.33 ms entre todos los frames");
    expect(r.realOnly == 1 && r.generated == 599 && !r.dropped, "fijo: solo el primero sale sin generado");

    r = simulate(2000, 300, steady, [](int i) { return 12.0 + 4.0 * noise(i); });
    expect(r.minGap > 8.2 && r.maxGap < 8.5, "recorrido variable de 12 a 16 ms: no llega a la pantalla");

    r = simulate(2000, 300, steady, [](int i) { return i == 1000 ? 30.0 : 14.0; });
    expect(r.ordered && !r.early && r.realOnly == 2, "un pico de 30 ms: se omite un generado");
    expect(r.maxGap < 24.0 && r.lastDelay < 16.6, "un pico de 30 ms: la latencia no se queda alta");

    r = simulate(3000, 300, steady, [](int i) { return i < 1000 ? 12.0 : 20.0; });
    expect(r.lastDelay > 21.0 && r.lastDelay < 22.0, "recorrido más largo: el retraso se adapta");

    r = simulate(2000, 300, [](int i) { return (i + 0.3 * (noise(i) - 0.5)) * period; }, [](int) { return 14.0; });
    expect(r.ordered && !r.early && r.generated > 1990, "juego irregular (±15 %): conserva los generados");
    expect(r.minGap > 5.0 && r.maxGap < 14.0, "juego irregular (±15 %): sin saltos dobles");

    r = simulate(1200, 900, steady, [](int i) { return i < 5 ? 45.0 : 14.0; }, 80.0);
    expect(r.minGap > 8.2 && r.maxGap < 8.5 && r.dropped < 12, "arranque atrasado: no se queda atorado a media velocidad");
    expect(r.lastDelay < 16.6, "arranque atrasado: la latencia vuelve a bajar");

    r = simulate(2000, 300, [](int i) { return i % 50 == 25 ? -1.0 : i * period; }, [](int) { return 14.0; });
    expect(r.ordered && r.maxGap < 26.0, "frames perdidos: hueco de un frame y recupera el ritmo");

    r = simulate(2000, 1100, [](int i) { return i < 1000 ? i * period : 1000 * period + (i - 1000) * 25.0; },
                 [](int) { return 14.0; });
    expect(r.minGap > 12.0 && r.maxGap < 13.0, "de 60 a 40 fps: se ajusta a 12.5 ms");

    r = simulate(400, 1000, [](int i) { return i * period + (i >= 200 ? 2000.0 : 0.0); }, [](int) { return 14.0; });
    expect(r.ordered && r.realOnly == 2, "pausa de 2 s: el primero al volver sale sin generado");

    r = simulate(1200, 600, [](int i) { return i < 600 ? i * period / 2 : 300 * period + (i - 600) * 40.0; },
                 [](int) { return 7.0; });
    expect(r.ordered && r.realOnly <= 3, "de 120 a 25 fps: vuelve a haber generados");

    // La auxiliar solo alcanza a uno de cada dos, o de cada seis.
    r = simulate(2000, 400, [](int i) { return i % 2 ? -1.0 : i * period; }, [](int) { return 30.0; });
    expect(r.minGap > 15.0 && r.maxGap < 18.5, "un par de cada dos: los muestra parejos");
    r = simulate(3000, 900, [](int i) { return i % 6 ? -1.0 : i * period; }, [](int) { return 90.0; });
    expect(r.ordered && r.realOnly <= 3 && r.minGap > 40.0, "un par de cada seis: conserva los generados");

    std::printf(failures ? "%d fallas\n" : "todo bien\n", failures);
    return failures ? 1 : 0;
}
