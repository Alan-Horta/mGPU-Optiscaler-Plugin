# freno2.py más memoria de aciertos: cuánta curva usar sale de cuánta habría servido en los frames pasados.
import math, random, sys
from freno import MOVES, PX
from freno2 import curve, full
C = curve(1)
def learned(keep, prior):
    def make():
        s = [0., 0.]                                    # lo que sirvió la curva, y cuánta curva hubo
        def seen(v, w, u, dt, dw, du):                  # u -> w -> v: qué habría dicho la curva de v
            d = C(w, u, 1, dt, du) / dt - w
            s[0] = keep * s[0] + d * (v - w); s[1] = keep * s[1] + d * d
        def p(v, w, f, dt, dw):
            c = max(0, min(1, (s[0] + prior ** 2) / (s[1] + prior ** 2)))
            line = v * f * dt; return line + c * (C(v, w, f, dt, dw) - line)
        return p, seen
    return make
def fixed(p): return lambda: (p, lambda *a: None)
def run(A0, dur, T, M, make, jit, hand, seed):
    rnd = random.Random(seed); errs = []; over = 0; steps = []
    wob = [(rnd.uniform(0, 6.28), rnd.uniform(8, 25), rnd.gauss(0, hand)) for _ in range(5)]
    A = lambda t: A0(t) + sum(k * math.sin(6.28 * f * t + q) for q, f, k in wob)
    for phase in range(6):
        t = [-T * phase / 6 - 8 * T]; policy, seen = make()
        while t[-1] < dur + 8 * T: t.append(t[-1] + T * max(.5, rnd.gauss(1, jit)))
        a = [A(x) for x in t]; shown = []; V = [0] + [(a[i] - a[i-1]) / (t[i] - t[i-1]) for i in range(1, len(t))]
        for i in range(3, len(t) - 1):
            dt, dw, du = t[i] - t[i-1], t[i-1] - t[i-2], t[i-2] - t[i-3]
            seen(V[i], V[i-1], V[i-2], dt, dw, du)
            for k in range(M):
                f = k / M; ang = a[i] + (policy(V[i], V[i-1], f, dt, dw) if k else 0); shown.append(ang); errs.append((ang - A(t[i] + f * dt)) * PX)
        for i in range(1, len(shown)): over = max(over, (shown[i-1] - shown[i]) * PX)
        for i in range(2, len(shown)): steps.append((shown[i] - 2 * shown[i-1] + shown[i-2]) * PX)
    r = lambda x: math.sqrt(sum(e * e for e in x) / len(x))
    return r(errs), over, r(steps)
SETS = {'girar y frenar': list(MOVES.values())}
for hz in (1.9, 3.8): SETS[f'balanceo {hz} Hz'] = [(lambda t, hz=hz: .012 * math.sin(6.28 * hz * t), 1.2)]
WAYS = [('todo', fixed(full)), ('curva', fixed(C)), ('aprende .5', learned(.5, .02)), ('aprende .7', learned(.7, .02)), ('aprende .85', learned(.85, .02)), ('aprende .7 +', learned(.7, .1))]
if __name__ == '__main__':
    for fps, M in ((17, 2), (34.5, 4), (60, 2)):
        for jit, hand, what in ((0, 0, 'perfecto'), (.08, .0003, 'normal'), (.2, .001, 'malo')):
            print(f'== {fps} fps {M}x, {what}: error px | regreso | tirones, por cada movimiento')
            for name, m in WAYS:
                line = f'{name:13s}'
                for moves in SETS.values():
                    rs = [run(A, d, 1 / fps, M, m, jit, hand, s) for A, d in moves for s in range(3)]
                    line += '  |' + ''.join(f'{sum(r[k] for r in rs)/len(rs):6.1f}' for k in range(3))
                print(line)
