// El ritmo de los frames y el aviso de que la salida no alcanza, con tiempos simulados, sin GPU.
#include "domain/overload_detector.h"
#include "domain/output_governor.h"
#include "domain/pacing_policy.h"
#include "common/clock.h"

#include <cstdio>
#include <functional>
#include <random>
#include <vector>

namespace {

int failures = 0;
void expect(bool ok, const char* what) {
    if (!ok) ++failures;
    std::printf("%s  %s\n", ok ? "bien" : "MAL ", what);
}

struct Result {
    double mean = 0, deviation = 0, worst = 0, latency = 0;
};

// interval(n): cuánto tarda el juego en el frame n. work(n): cuánto tarda en estar listo el generado.
Result simulate(int frames, int skip, const std::function<double(int)>& interval, const std::function<double(int)>& work) {
    PacingPolicy policy;
    std::vector<double> gaps;
    double submitted = 0, shown = 0, latency = 0;
    for (int n = 0; n < frames; ++n) {
        submitted += interval(n);
        policy.observe(submitted, static_cast<std::uint64_t>(n));
        const auto plan = policy.next(submitted + work(n));
        if (!plan) continue;
        if (n > skip) {
            gaps.push_back(plan->firstAt - shown);
            gaps.push_back(plan->lastAt - plan->firstAt);
            latency += plan->lastAt - submitted;
        }
        shown = plan->lastAt;
    }
    Result r;
    for (double g : gaps) r.mean += g;
    r.mean /= static_cast<double>(gaps.size());
    for (double g : gaps) {
        r.deviation += (g - r.mean) * (g - r.mean);
        r.worst = std::max(r.worst, std::abs(g - r.mean));
    }
    r.deviation = std::sqrt(r.deviation / static_cast<double>(gaps.size()));
    r.latency = latency / (static_cast<double>(gaps.size()) / 2);
    return r;
}

void show(const char* what, const Result& r) {
    std::printf("      %s: cada %.2f ms, desviación %.2f, peor %.2f, del juego a la pantalla %.1f ms\n", what, r.mean, r.deviation, r.worst, r.latency);
}

}  // namespace

int main() {
    std::mt19937 random(7);
    std::normal_distribution<double> normal;
    const auto steady = [](int) { return 1000.0 / 60; };
    const auto work = [](int) { return 13.6; };
    {
        const Result r = simulate(600, 100, steady, work);
        show("60 fps parejos", r);
        expect(std::abs(r.mean - 1000.0 / 120) < 0.01 && r.worst < 0.05, "60 fps parejos salen a 120 parejos");
        expect(r.latency < 13.6 + 1000.0 / 120 + 1.5, "sin acumular espera de más");
    }
    {
        const Result r = simulate(3000, 100, [&](int) { return 1000.0 / 60 + normal(random) * 0.7; }, [&](int) { return 13.6 + normal(random) * 0.4; });
        show("60 fps con variación normal", r);
        expect(r.deviation < 0.7, "la variación del juego no se nota más que en el juego mismo");
    }
    {
        const Result r = simulate(600, 200, steady, [](int n) { return n == 300 ? 22.0 : 13.6; });
        show("un frame tarde", r);
        expect(r.worst > 5 && std::abs(r.mean - 1000.0 / 120) < 0.05, "un frame tarde se nota una vez y no se arrastra");
    }
    {
        const Result r = simulate(600, 300, [](int n) { return n < 200 ? 1000.0 / 60 : 1000.0 / 40; }, work);
        show("baja de 60 a 40 fps", r);
        expect(std::abs(r.mean - 12.5) < 0.05 && r.worst < 0.2, "si el juego baja a 40 fps, se adapta a 80");
    }
    {
        const Result r = simulate(600, 300, [](int n) { return n < 200 ? 1000.0 / 40 : 1000.0 / 70; }, work);
        show("sube de 40 a 70 fps", r);
        expect(std::abs(r.mean - 1000.0 / 140) < 0.05 && r.worst < 0.2, "y si sube a 70, a 140");
        expect(r.latency < 13.6 + 1000.0 / 140 + 1.5, "sin quedarse con la espera de antes");
    }
    {
        // Medido en el juego de prueba: al arrancar la segunda GPU no alcanzaba, se mostraba uno de cada
        // dos, y al mejorar seguía así. Aquí el que presenta toma siempre el más nuevo que esté listo.
        PacingPolicy policy;
        constexpr double kInterval = 1000.0 / 60, kWork = 13.6;
        double free = 0;
        int shown = 0, lost = 0;
        while (shown < 400) {
            int newest = std::max(shown + 1, static_cast<int>((free - kWork) / kInterval));
            if (shown < 100) newest = shown + 2;  // todavía no alcanza
            else lost += newest - shown - 1;
            const double submitted = newest * kInterval;
            policy.observe(submitted, static_cast<std::uint64_t>(newest));
            const auto plan = policy.next(submitted + kWork);
            free = plan ? std::max(plan->lastAt, free) : submitted + kWork;
            shown = newest;
        }
        std::printf("      al volver a alcanzar pierde %d de 300\n", lost);
        expect(lost <= 5, "perder frames un rato no hace que se sigan perdiendo");
    }
    {
        PacingPolicy p;
        p.observe(0, 1);
        expect(!p.next(5), "con un solo frame no hay ritmo");
        p.observe(16, 2);
        const auto a = p.next(30);
        p.observe(1000, 3);
        const auto b = p.next(1014);
        expect(a && b && b->firstAt >= 1014 && b->firstAt < 1020, "tras una pausa empieza de nuevo");
        p.observe(1016, 4);
        p.restart();
        const auto c = p.next(1030);
        expect(c && c->firstAt >= 1030 && c->lastAt > c->firstAt, "y tras un frame sin generar también");
    }
    {
        OverloadDetector d;
        const auto during = [&](int seconds, double real, double lost) {
            for (int i = 0; i < seconds; ++i) d.observe(real, lost);
            return d.overloaded();
        };
        expect(!during(1, 60, 10) && !during(5, 60, 0), "un tirón suelto no avisa");
        expect(!during(10, 130, 2), "perder muy poco tampoco");
        expect(!during(2, 140, 13) && during(1, 140, 13), "perder 3 segundos seguidos avisa");
        expect(d.suggestedCap() == 120, "y sugiere lo que sí sale, con aire");
        expect(during(2, 100, 0) && !during(1, 100, 0) && d.suggestedCap() == 0, "se quita tras 3 segundos sin perder");
        expect(!during(10, 0, 50), "sin generar no avisa");
    }
    {
        // 3x a 40 fps; el segundo generado tarda más de lo que dura un paso.
        PacingPolicy p;
        const double interval = 25, tail = 10;
        double shown = 0, worst = 0;
        bool inTime = true;
        for (int n = 0; n < 400; ++n) {
            const double submitted = n * interval, ready = submitted + 14 + normal(random) * 0.3;
            p.observe(submitted, static_cast<std::uint64_t>(n));
            const double after[] = {0, tail, 0};
            const auto plan = p.next(ready, 2, after);
            if (!plan) continue;
            if (n > 100) {
                worst = std::max({worst, std::abs(plan->firstAt - shown - interval / 3), std::abs(plan->lastAt - plan->firstAt - 2 * plan->step)});
                inTime = inTime && plan->firstAt + plan->step >= ready + tail;
            }
            shown = plan->lastAt;
        }
        std::printf("      3x a 40 fps: peor diferencia %.2f ms\n", worst);
        expect(worst < 0.5, "3x sale en tres pasos iguales");
        expect(inTime, "y ningún generado se planea antes de estar listo");
    }
    {
        // Extrapolando a 60 fps: el real está listo a los 6 ms y su generado tarda 11 más, que no caben en un paso.
        // Antes y después, interpolando. El cambio no debe dejar huecos ni hacer que se salgan de su ritmo.
        PacingPolicy p;
        const double interval = 1000.0 / 60, step = interval / 2;
        double shown = 0, worst = 0, latency = 0;
        bool inTime = true;
        for (int n = 0; n < 900; ++n) {
            const bool ahead = n >= 300 && n < 600;
            const double submitted = n * interval, ready = submitted + (ahead ? 6 : 14);
            p.observe(submitted, static_cast<std::uint64_t>(n));
            if (n == 300 || n == 600) p.reordered();
            const double after[] = {0, ahead ? 11.0 : -8.0};
            const auto plan = p.next(ready, 1, after);
            if (!plan) continue;
            if ((n > 100 && n < 300) || (n > 400 && n < 600) || n > 700) worst = std::max(worst, std::abs(plan->firstAt - shown - step));
            if (n == 599) latency = plan->firstAt - submitted;
            if (ahead) inTime = inTime && plan->firstAt + step >= ready + 11;
            shown = plan->lastAt;
        }
        std::printf("      extrapolando: el real sale a los %.1f ms, peor diferencia %.2f\n", latency, worst);
        expect(worst < 0.1 && inTime, "extrapolar también sale parejo y espera lo justo a su generado");
        expect(latency > 6 + 11 - step && latency < 6 + 11 - step + 1.5, "sin retener el real de más");
    }
    {
        // Salida de 7 ms por imagen, 4x: el juego quiere 20 ms por frame y necesita 28.
        OutputGovernor g;
        double t = 0, behind = 0, game = 20;
        const auto play = [&](int frames, double perImage) {
            for (int n = 0; n < frames; ++n) {
                const double wanted = std::max(20.0, g.interval(4));
                behind = std::clamp(behind + 4 * perImage - wanted, 0.0, 30.0);
                const double cycle = behind > 0 ? 4 * perImage : wanted;  // atrasada va a su velocidad
                game += 0.1 * (wanted - game);
                t += cycle;
                g.observe({t, 4, game / 4, behind, behind > 0 ? cycle * 0.8 : 1, game});
            }
        };
        play(3, 5);
        t += 300;  // un tirón
        g.observe({t, 4, 5, 200, 290, 20});
        play(3, 5);
        expect(g.interval(4) == 0, "un tirón suelto no frena al juego");
        play(100, 7);
        expect(g.interval(4) > 27.5 && g.interval(4) < 29, "la salida lenta sí, a su velocidad");
        play(600, 7);
        expect(behind < 3 && g.interval(4) > 27, "y se mantiene sin atrasarse");
        play(600, 4);
        expect(g.interval(4) == 0, "si la salida ya alcanza, lo suelta");
        for (int n = 0; n < 100; ++n) g.observe({t += 28, 4, 5, 20, 3, 20});
        expect(g.interval(4) == 0, "atraso que no es de la salida no frena");
    }
    // Tras una pausa larga de la salida, como con la ventana tapada, el juego no se queda lento.
    for (double slow : {100.0, 45.0}) {
        OutputGovernor g;
        PacingPolicy pacing;
        double t = 0, presented = 0, behind = 0, worst = 0, recovered = 0;
        std::uint64_t seq = 0;
        while (t < 60000) {
            const double perImage = t < 20000 ? slow : 7;
            const double game = std::max(16.0, g.interval(2));
            behind = std::clamp(behind + 2 * perImage - game, 0.0, 2 * perImage);
            const double cycle = behind > 0 ? 2 * perImage : game;
            t += cycle;
            presented += game;
            pacing.observe(presented, ++seq);
            if (pacing.next(presented)) g.observe({t, 2, game / 2, behind, behind > 0 ? cycle * 0.8 : 1, pacing.interval()});
            else g.pause();
            worst = std::max(worst, g.interval(2));
            if (t > 20000 && !recovered && g.interval(2) < 20) recovered = t - 20000;
        }
        std::printf("      salida a %.0f ms por imagen: freno de hasta %.0f ms, se quita en %.1f s\n", slow, worst, recovered / 1000);
        expect(recovered > 0 && recovered < 10000 && worst <= 80 && (slow > 50 || worst > 40), "tras una salida muy lenta, el freno se quita");
    }
    {
        OutputGovernor g;
        for (int n = 1; n < 50; ++n) g.observe({n * 28.0, 4, 5, 20, 25, 20});
        const double before = g.interval(4);
        for (int n = 0; n < 60; ++n) g.pause();
        expect(before > 25 && g.interval(4) == 0, "si deja de generar, se olvida del freno");
    }
    {
        const auto cpu = [] {
            FILETIME a{}, b{}, kernel{}, user{};
            GetThreadTimes(GetCurrentThread(), &a, &b, &kernel, &user);
            return (static_cast<double>(kernel.dwLowDateTime) + user.dwLowDateTime) / 10'000;
        };
        const PreciseTimer timer;
        const double start = nowMs(), before = cpu();
        for (int n = 1; n <= 20; ++n) timer.waitUntil(start + n * 25, nullptr);
        const double used = cpu() - before, took = nowMs() - start;
        std::printf("      %.1f ms esperando, %.1f de procesador\n", took, used);
        expect(took >= 500 && took < 510 && used < 120, "esperar sin aviso de parar no gasta un núcleo");
    }
    std::printf("%s\n", failures ? "FALLÓ" : "todo bien");
    return failures ? 1 : 0;
}
