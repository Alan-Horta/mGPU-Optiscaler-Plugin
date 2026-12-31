# Igual que freno.py, con duración de frame irregular y ruido de la mano; la política conoce las duraciones pasadas.
import math, random
from freno import MOVES, PX
def curve(c, stop=True, noise=0):
    def p(v, w, f, dt, dw):                         # v, w: velocidad media (rad/s) del último frame y del anterior
        a = c * (v - w) / ((dt + dw) / 2)
        if abs(v - w) * dt < noise: a = 0
        now = v + a * dt / 2; t = f * dt
        if stop and a * v < 0:
            if now * v <= 0: return 0
            t = min(t, -now / a)
        if stop and a * v > 0: t2 = t
        return now * t + a * t * t / 2
    return p
def full(v, w, f, dt, dw): return v * f * dt
def run(move, T, M, policy, hold, jit, hand, seed):
    A0, dur = move; rnd = random.Random(seed); errs = []; over = 0; steps = []
    wob = [(rnd.uniform(0, 6.28), rnd.uniform(8, 25), rnd.gauss(0, hand)) for _ in range(5)]   # temblor, 8 a 25 Hz
    A = lambda t: A0(t) + sum(k * math.sin(6.28 * f * t + p) for p, f, k in wob)
    for phase in range(6):
        t = [-T * phase / 6 - 3 * T]
        while t[-1] < dur + 8 * T: t.append(t[-1] + T * max(.5, rnd.gauss(1, jit)))
        a = [A(x) for x in t]; shown = []
        for i in range(2, len(t) - 1):
            dt, dw = t[i] - t[i-1], t[i-1] - t[i-2]; v, w = (a[i] - a[i-1]) / dt, (a[i-1] - a[i-2]) / dw
            for k in range(M):
                f = k / M - hold / M
                ang = a[i] + (policy(v, w, f, dt, dw) if f > 0 else v * f * dt); shown.append(ang); errs.append((ang - A(t[i] + f * dt)) * PX)
        for i in range(1, len(shown)): over = max(over, (shown[i-1] - shown[i]) * PX)
        for i in range(2, len(shown)): steps.append((shown[i] - 2 * shown[i-1] + shown[i-2]) * PX)
    r = lambda x: math.sqrt(sum(e*e for e in x) / len(x))
    return r(errs), over, r(steps)
WAYS = [('todo', full, 0), ('curva', curve(1, False), 0), ('curva y para', curve(1), 0), ('0.7 y para', curve(.7), 0), ('0.5 y para', curve(.5), 0), ('retiene 1', full, 1), ('ret. 1+curva', curve(1), 1), ('ret. 1+0.7', curve(.7), 1)]
if __name__ == '__main__':
  for fps, M in ((34.5, 4), (60, 2), (60, 4)):
    for jit, hand, what in ((0, 0, 'perfecto'), (.08, .0003, 'normal'), (.2, .001, 'malo')):
        print(f'== {fps} fps {M}x, {what}: error px | regreso | tirones')
        for name, p, h in WAYS:
            rs = [run(m, 1 / fps, M, p, h, jit, hand, s) for m in MOVES.values() for s in range(4)]
            print(f'{name:14s} {sum(r[0] for r in rs)/len(rs):6.1f} {sum(r[1] for r in rs)/len(rs):6.1f} {sum(r[2] for r in rs)/len(rs):6.1f}')
