// Reglas del reparto de frames, sin GPU.
#include "domain/latest_frame_ring.h"

#include <cstdio>

namespace {
int failures = 0;
void expect(bool ok, const char* what) {
    if (!ok) ++failures;
    std::printf("%s  %s\n", ok ? "bien" : "MAL ", what);
}
}  // namespace

int main() {
    using Ring = LatestFrameRing<int, 3>;
    {
        Ring r;
        expect(!r.takeNewest(100, 1) && r.nextPending() == 0, "vacío: no hay nada que tomar");
        for (std::uint64_t seq = 1; seq <= 3; ++seq) r.publish(*r.acquire(0, 0).slot, seq, static_cast<int>(seq));
        expect(r.nextPending() == 1, "avisa del primero que terminará");
        expect(!r.takeNewest(0, 1), "la copia no terminó: no se entrega");
        expect(!r.acquire(0, 0).slot, "todo en uso por la GPU: el juego no espera ni pisa nada");
        const auto t = r.takeNewest(2, 1);
        expect(t && t->seq == 2 && t->payload == 2 && t->dropped == 1, "entrega el más nuevo terminado y descarta el viejo");
        expect(r.nextPending() == 3, "el tercero sigue pendiente");
        const auto a = r.acquire(2, 0);
        expect(a.slot && *a.slot != t->slot && a.dropped == 0, "reusa el descartado, no el que se está leyendo");
        r.publish(*a.slot, 4, 4);
        const auto b = r.acquire(3, 0);
        expect(b.slot && b.dropped == 1, "sin libres, se pierde el listo más viejo");
        r.publish(*b.slot, 5, 5);
        expect(!r.acquire(3, 0).slot, "el que se lee no se toca antes de su fence");
        const auto c = r.acquire(3, 1);
        expect(c.slot && *c.slot == t->slot && c.dropped == 0, "al llegar su fence queda libre");
    }
    {
        Ring r;
        r.publish(*r.acquire(0, 0).slot, 1, 0);
        r.publish(*r.acquire(0, 0).slot, 2, 0);
        r.takeNewest(1, 1);
        expect(r.reset() == 1, "al parar cuenta solo los que no se entregaron");
        expect(r.nextPending() == 0 && r.acquire(0, 0).slot, "y queda como nuevo");
    }
    {
        // Quien recibe toma antes de que la GPU termine: lo que se descarta sigue siendo de ella.
        Ring r;
        for (std::uint64_t seq = 1; seq <= 3; ++seq) r.publish(*r.acquire(0, 0).slot, seq, 0);
        const auto t = r.takeNewest(3, 1);
        expect(t && t->seq == 3 && t->dropped == 2, "se puede tomar lo que la GPU aún no termina");
        expect(!r.acquire(0, 0).slot, "pero lo descartado no se reescribe mientras ella lo usa");
        const auto a = r.acquire(1, 0);
        expect(a.slot && *a.slot != t->slot && a.dropped == 0, "y al terminar queda libre");
        r.takeNewest(3, 2);
        expect(r.reset() == 0, "lo descartado no se cuenta otra vez al parar");
    }
    std::printf("%s\n", failures ? "FALLÓ" : "todo bien");
    return failures ? 1 : 0;
}
