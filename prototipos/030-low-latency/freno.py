# Cuánto se equivoca de lugar la cámara al adelantar, con giros parecidos a los de una mano. Sin GPU: son cuentas.
import math, random
PX = 3440 / 2 / math.tan(math.radians(45))   # px por radián al centro, con 90 grados de campo
def minjerk(D, d):
    def a(t):
        s = min(max(t / d, 0), 1); return D * (10 * s**3 - 15 * s**4 + 6 * s**5)
    return a
def stick(speed, up, hold, down):            # mando: acelera, mantiene y suelta
    def a(t):
        if t <= 0: return 0
        x = min(t, up); r = speed * x * x / (2 * up)
        if t > up: r += speed * min(t - up, hold)
        if t > up + hold:
            y = min(t - up - hold, down); r += speed * (y - y * y / (2 * down)) if down > 0 else 0
        return r
    return a
R = math.radians
MOVES = {
  'raton rapido 60g/200ms': (minjerk(R(60), .2), .2), 'raton medio 40g/350ms': (minjerk(R(40), .35), .35), 'raton lento 20g/500ms': (minjerk(R(20), .5), .5),
  'mando suave': (stick(R(120), .12, .4, .1), .62), 'mando suelta de golpe': (stick(R(120), .05, .4, .001), .451)}
def run(move, T, M, policy, hold=0):
    A, dur = move; errs = []; over = 0; steps = []
    for phase in range(8):
        t0 = -T * phase / 8 - 3 * T; shown = []
        n = int((dur + 8 * T) / T) + 4
        a = [A(t0 + i * T) for i in range(n + 1)]
        for i in range(2, n):
            v, w = a[i] - a[i-1], a[i-1] - a[i-2]
            for k in range(M):
                f = k / M - hold / M                      # hold: pasos que se retiene el real
                t = t0 + i * T + f * T
                ang = a[i] + policy(v, w, f, T) if f > 0 else (a[i] + v * f)
                nxt = a[i+1]
                shown.append(ang); true = A(t); errs.append((ang - true) * PX)
        for i in range(1, len(shown)):
            back = shown[i-1] - shown[i]
            if back > 1e-9: over = max(over, back * PX)      # la imagen regresa: el tirón que se nota al frenar
        for i in range(2, len(shown)): steps.append((shown[i] - 2 * shown[i-1] + shown[i-2]) * PX)
    mov = [e for e in errs if abs(e) > 0.01] or [0]
    return math.sqrt(sum(e*e for e in mov) / len(mov)), max(map(abs, errs)), over, math.sqrt(sum(s*s for s in steps) / len(steps))
def cap(ms): return lambda v, w, f, T: v * min(f, ms / 1000 / T)
def full(v, w, f, T): return v * f
def scale(c): return lambda v, w, f, T: v * f * c
def quad(c): return lambda v, w, f, T: v * f + c * (v - w) * (f + f * f) / 2
def brake(c):                                 # solo si va frenando, y sin pasar de detenerse
    def p(v, w, f, T):
        a = v - w
        if a * v >= 0: return v * f
        a *= c; v2 = v + a / 2                    # velocidad al llegar al real, no la media del frame anterior
        if v2 * v <= 0: return 0
        stop = -v2 / a; g = min(f, stop); return v2 * g + a * g * g / 2
    return p
WAYS = [('todo', full, 0), ('tope 16', cap(16), 0), ('tope 12', cap(12), 0), ('tope 8', cap(8), 0), ('80 %', scale(.8), 0), ('curva', quad(1), 0), ('curva 1/2', quad(.5), 0),
        ('frena', brake(1), 0), ('frena 1/2', brake(.5), 0), ('retiene 1', full, 1), ('retiene 1+frena', brake(1), 1), ('retiene 2', full, 2), ('no adelanta', scale(0), 0)]
for fps, M in ((34.5, 4), (60, 2), (60, 4), (45, 3)):
    print(f'== {fps} fps, {M}x      error medio px | peor px | regreso px | tirones')
    for name, p, h in WAYS:
        if h >= M: continue
        rs = [run(m, 1 / fps, M, p, h) for m in MOVES.values()]
        print(f'{name:16s} {sum(r[0] for r in rs)/len(rs):6.1f} {max(r[1] for r in rs):6.0f} {max(r[2] for r in rs):6.0f} {sum(r[3] for r in rs)/len(rs):6.1f}   | ' + ' '.join(f'{r[0]:5.1f}/{r[2]:3.0f}' for r in rs))
