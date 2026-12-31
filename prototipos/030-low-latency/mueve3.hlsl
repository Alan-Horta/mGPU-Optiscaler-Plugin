// Pasada de Low latency, versión 3. Dos capas: lo que se ve, y lo último que se vio justo detrás de eso, cada una con su
// profundidad y su movimiento propio. Las dos se mueven al momento pedido; la segunda sale donde la primera deja huecos.
cbuffer C : register(b0) {
    float2 outSize, inSize;
    float ahead; uint mode; uint first; float pace;  // cuánto duró este frame entre lo que duró el anterior
    float2 tangent; float nearPlane; float unused1;
    float2 jitter; float2 unused2;
    float4 given0, given1, given2;
};
#define ON(b) ((mode & (b)) != 0)
#define MEMORY 1
#define GUESS_UI 4
#define SPLIT_UI 8
#define CRACKS 32
#define MASK_UI 16    // whole = sin interfaz, y solo se usa para saber dónde hay
#define KNOWN 256
#define BY_COLOR 64   // ensanchar solo donde el color se parece más a lo de adelante
#define TRY_NEAR 128  // si el origen no es de esa superficie, probar con las vecinas
#define TINT 2048
#define CURVE 512       // la cámara sigue la curva que lleva: si va frenando, frena
#define BLIND 16384     // la curva siempre entera, para comparar
#define CURVE_OWN 1024  // lo mismo para lo que se mueve por su cuenta
Texture2D<float4> real : register(t0);
Texture2D<float> depth : register(t1);
Texture2D<float2> motion : register(t2);
Texture2D<float4> whole : register(t3);
Texture2D<float4> before : register(t4);     // el real anterior
Texture2D<float4> shown : register(t5);      // de lo visible: x profundidad con el borde ensanchado, yz movimiento propio, w hay interfaz
Texture2D<float4> shownBefore : register(t6);
Texture2D<float4> behind : register(t7);     // de lo de atrás: x profundidad o -1, yz movimiento propio
Texture2D<float4> behindColor : register(t8);
Texture2D<uint> landed : register(t9);
Texture2D<uint> landedBehind : register(t10);
Texture2D<float2> moves : register(t11);     // a dónde va cada punto visible, en fracción de pantalla
Texture2D<float2> movesBehind : register(t12);
Texture2D<float2> motionBefore : register(t14);
Texture2D<float> still : register(t13);      // cuánto parece interfaz cada píxel, de 0 a 1
RWTexture2D<float4> out0 : register(u0);
RWTexture2D<uint> splat : register(u1);
RWTexture2D<uint> splatBehind : register(u2);
RWTexture2D<float2> outMoves : register(u4);
RWTexture2D<float2> outMovesBehind : register(u5);
RWStructuredBuffer<float4> cam : register(u3);  // 0-2: hacia el anterior; 3-5: hacia el pedido; 6: ajuste; 7-9: del anterior a este
SamplerState lin : register(s0);
static const float kNear = 1.04, kSame = 1.25, kLoose = 1.4, kTiny = 1e-6;

float inverseZ(float d) { return d / nearPlane; }
float2 toPlane(float2 uv) { return (uv * 2 - 1) * float2(1, -1) * tangent; }
float2 toUv(float2 n) { return n / tangent * float2(0.5, -0.5) + 0.5; }
float2 carried(float2 uv, float d, float4 r0, float4 r1, float4 r2) {
    float4 v = float4(toPlane(uv), 1, inverseZ(d));
    float3 w = float3(dot(r0, v), dot(r1, v), dot(r2, v));
    return toUv(w.xy / max(w.z, 1e-3));
}
float2 uvOf(int2 t) { return (t + 0.5 + jitter) / inSize; }
int2 texelOf(float2 p) { return clamp(int2(p / outSize * inSize - jitter), 0, int2(inSize) - 1); }
float4 sharp(Texture2D<float4> t, float2 p) {
    float2 c = floor(p - 0.5) + 0.5, f = p - c;
    float2 w0 = f * (-0.5 + f * (1 - 0.5 * f)), w1 = 1 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);
    float2 w12 = w1 + w2, i = 1 / outSize, p0 = (c - 1) * i, p3 = (c + 2) * i, p12 = (c + w2 / w12) * i;
    float4 s = float4(t.SampleLevel(lin, p12, 0).rgb, 1) * w12.x * w12.y;
    s += float4(t.SampleLevel(lin, float2(p0.x, p12.y), 0).rgb, 1) * w0.x * w12.y + float4(t.SampleLevel(lin, float2(p3.x, p12.y), 0).rgb, 1) * w3.x * w12.y;
    s += float4(t.SampleLevel(lin, float2(p12.x, p0.y), 0).rgb, 1) * w12.x * w0.y + float4(t.SampleLevel(lin, float2(p12.x, p3.y), 0).rgb, 1) * w12.x * w3.y;
    return float4(max(s.rgb / s.a, 0), 1);
}
// Dónde va estar dentro de f frames algo que avanzó v en el último y w en el anterior. Va por la curva de esos tres puntos,
// y si está frenando no pasa de donde se detiene.
float3 follow(float3 v, float3 w, float f) {
    float3 a = (v - w * pace) * (2 * pace / (pace + 1)), now = v + a / 2; float along = dot(a, v);
    if (along < 0 && f > 0) { float speed = dot(now, v); if (speed <= 0) return 0; f = min(f, -speed / along); }
    return now * f + a * f * f / 2;
}
// Cuánta curva conviene (0 a 1): la que habría acertado en los frames pasados. Al balancearse o temblar, la curva se equivoca.
float trust(float2 seen, float3 v) { float base = dot(v, v) * 1e-4 + 1e-14; return saturate((seen.x + base) / (seen.y + base)); }
float2 learn(float2 seen, float3 v, float3 w, float3 u) { float3 d = follow(w, u, 1) - w; return seen * 0.85 + float2(dot(d, v - w), dot(d, d)); }
groupshared float gs[64][28];
groupshared float total[28];
groupshared float3x3 sharedR; groupshared float3 sharedT; groupshared float2 shared2;
// La matriz es simétrica y positiva: no hace falta buscar pivote, y con índices fijos todo queda en registros.
void solve6(inout float a[6][7]) {
    [unroll] for (int c = 0; c < 6; ++c) {
        float p = 1 / max(a[c][c], 1e-12);
        [unroll] for (int k = c; k < 7; ++k) a[c][k] *= p;
        [unroll] for (int r = 0; r < 6; ++r) if (r != c) { float f = a[r][c]; [unroll] for (int k2 = c; k2 < 7; ++k2) a[r][k2] -= f * a[c][k2]; }
    }
}
float3x3 turn(float3 w) {
    float a = length(w); if (a < 1e-7) return float3x3(1, 0, 0, 0, 1, 0, 0, 0, 1);
    float3 u = w / a; float s = sin(a), c = cos(a), k = 1 - c;
    return float3x3(c + u.x * u.x * k, u.x * u.y * k - u.z * s, u.x * u.z * k + u.y * s, u.y * u.x * k + u.z * s, c + u.y * u.y * k, u.y * u.z * k - u.x * s,
                    u.z * u.x * k - u.y * s, u.z * u.y * k + u.x * s, c + u.z * u.z * k);
}
float3 axisOf(float3x3 m) {
    float3 v = float3(m._32 - m._23, m._13 - m._31, m._21 - m._12) / 2; float s = length(v), c = (m._11 + m._22 + m._33 - 1) / 2;
    return s < 1e-7 ? v : v / s * atan2(s, c);
}
[numthreads(64, 1, 1)] void fit(uint3 id : SV_DispatchThreadID, uint gi : SV_GroupIndex) {
    // La profundidad entra dividida entre su valor típico, para que rotar y avanzar pesen parecido.
    float2 mean = 0; for (int a0 = 0; a0 < 48; ++a0) { uint n0 = gi * 48 + a0; float d0 = depth[int2(frac(float2(n0 * 0.7548777, n0 * 0.5698403) + 0.5) * inSize)]; if (d0 > 1e-6) mean += float2(log(d0), 1); }
    gs[gi][0] = mean.x; gs[gi][1] = mean.y; GroupMemoryBarrierWithGroupSync();
    if (gi == 0) { mean = 0; for (int g0 = 0; g0 < 64; ++g0) mean += float2(gs[g0][0], gs[g0][1]); shared2 = mean; }
    GroupMemoryBarrierWithGroupSync();
    const float scale = shared2.y > 0 ? exp(shared2.x / shared2.y) : 1;
    float3x3 R = float3x3(1, 0, 0, 0, 1, 0, 0, 0, 1); float3 T = 0; float good = 0;
    for (int round_ = 0; round_ < 6; ++round_) {
        float limit = round_ == 0 ? 1e9 : round_ == 1 ? 0.05 : round_ == 2 ? 0.02 : 0.004;
        float mine[28]; int k; [unroll] for (k = 0; k < 28; ++k) mine[k] = 0;
        for (int s = 0; s < 48; ++s) {
            uint n = gi * 48 + s; float2 u = frac(float2(n * 0.7548777, n * 0.5698403) + 0.5);
            int2 t = int2(u * inSize); float d = depth[t]; float2 uv = (t + 0.5 + jitter) / inSize, was = toPlane(uv + motion[t]), v = toPlane(uv);
            float q = d / scale; float3 w = mul(R, float3(v, 1)) + T * q; if (w.z < 0.05) continue;
            float2 n2 = w.xy / w.z, e = was - n2; float len = length(e), weight = len > limit ? 0 : 1 / ((len + 0.0005) * (1 + q * q));  // lo pegado a la cámara, como el arma, pesa poco
            // d(n2)/d(giro) y d(n2)/d(avance), con el giro aplicado después de R
            float iz = 1 / w.z; float3 jx = float3(iz, 0, -w.x * iz * iz), jy = float3(0, iz, -w.y * iz * iz);
            float3 rx = cross(w, jx), ry = cross(w, jy);
            float a[6] = {rx.x, rx.y, rx.z, jx.x * q, jx.y * q, jx.z * q}, b[6] = {ry.x, ry.y, ry.z, jy.x * q, jy.y * q, jy.z * q};
            int at = 0;
            [unroll] for (int i = 0; i < 6; ++i) { [unroll] for (int j = i; j < 6; ++j) mine[at++] += weight * (a[i] * a[j] + b[i] * b[j]); }
            [unroll] for (int m = 0; m < 6; ++m) mine[21 + m] += weight * (a[m] * e.x + b[m] * e.y);
            mine[27] += len < 0.0015 ? 1 : 0;
        }
        [unroll] for (k = 0; k < 28; ++k) gs[gi][k] = mine[k];
        GroupMemoryBarrierWithGroupSync();
        if (gi < 28) { float sum = 0; for (int g = 0; g < 64; ++g) sum += gs[g][gi]; total[gi] = sum; }
        GroupMemoryBarrierWithGroupSync();
        if (gi == 0) {
            float A[6][7]; int z = 0;
            [unroll] for (int i2 = 0; i2 < 6; ++i2) [unroll] for (int j2 = i2; j2 < 6; ++j2) { A[i2][j2] = total[z]; A[j2][i2] = total[z]; ++z; }
            [unroll] for (int m2 = 0; m2 < 6; ++m2) { A[m2][6] = total[21 + m2]; A[m2][m2] = A[m2][m2] * 1.0001 + 1e-4; }
            solve6(A);
            float3x3 D = turn(float3(A[0][6], A[1][6], A[2][6]));
            sharedR = mul(D, R); sharedT = mul(D, T) + float3(A[3][6], A[4][6], A[5][6]);
        }
        GroupMemoryBarrierWithGroupSync();
        R = sharedR; T = sharedT; good = total[27] / 3072;
    }
    if (gi == 0) {
        float3 t2 = T / scale * nearPlane;
        cam[0] = float4(R[0], t2.x); cam[1] = float4(R[1], t2.y); cam[2] = float4(R[2], t2.z); cam[6] = float4(good, axisOf(R));
        float3x3 I = transpose(R); float3 t3 = -mul(I, t2); cam[7] = float4(I[0], t3.x); cam[8] = float4(I[1], t3.y); cam[9] = float4(I[2], t3.z);
        // Lo que giró y avanzó en este frame, y en el anterior; tras un corte no hay anterior.
        float4 w = float4(-axisOf(R), 0), step = float4(mul(I, t2), 0); bool fresh = first || good < 0.3 || cam[14].x < 0.5;
        if (fresh) cam[15] = 0; else { cam[15].xy = learn(cam[15].xy, w.xyz, cam[12].xyz, cam[10].xyz); cam[15].zw = learn(cam[15].zw, step.xyz, cam[13].xyz, cam[11].xyz); }
        if (fresh) { cam[10] = w; cam[11] = step; } else { cam[10] = cam[12]; cam[11] = cam[13]; }
        cam[12] = w; cam[13] = step; cam[14] = first ? 0 : 1;
    }
}
[numthreads(1, 1, 1)] void next(uint3 id : SV_DispatchThreadID) {
    if (ON(KNOWN)) { cam[3] = given0; cam[4] = given1; cam[5] = given2; return; }
    float3 w = cam[12].xyz * ahead, move = cam[13].xyz * ahead;
    if (ON(CURVE)) {
        w = lerp(w, follow(cam[12].xyz, cam[10].xyz, ahead), ON(BLIND) ? 1 : trust(cam[15].xy, cam[12].xyz));
        move = lerp(move, follow(cam[13].xyz, cam[11].xyz, ahead), ON(BLIND) ? 1 : trust(cam[15].zw, cam[13].xyz));
    }
    float3x3 N = turn(w); float3 t = -mul(N, move);
    cam[3] = float4(N[0], t.x); cam[4] = float4(N[1], t.y); cam[5] = float4(N[2], t.z);
}


// ---------------------------------------------------------------- interfaz
float off(float3 a, float3 b) { a = abs(a - b); return max(a.r, max(a.g, a.b)); }
// Interfaz: lo que sigue igual en la pantalla aunque sus vectores digan que ahí todo se mueve. Un frame engaña, varios no.
[numthreads(8, 8, 1)] void watch(uint3 id : SV_DispatchThreadID) {
    int2 p = id.xy; float3 c = real[p].rgb; float old = first ? 0 : still[p]; 
    if (off(c, before[p].rgb) > 0.025) {  // el filo de una letra se mezcla con lo que pasa por debajo: va con ella
        float touch = first ? 0 : max(max(still[p + int2(1, 0)], still[p - int2(1, 0)]), max(still[p + int2(0, 1)], still[p - int2(0, 1)]));
        out0[p] = touch > 0.95 ? 0.75 : 0; return;
    }
    float2 mv = motion[texelOf(p + 0.5)], px = mv * outSize; if (dot(px, px) < 2) { out0[p] = old; return; }
    if (off(c, before.SampleLevel(lin, (p + 0.5) / outSize + mv, 0).rgb) > 0.06) { out0[p] = min(1, old + 0.26); return; }
    // Aquí no se nota si se mueve o no: vale lo que digan los de al lado del mismo color.
    static const int2 near[4] = {int2(3, 0), int2(-3, 0), int2(0, 2), int2(0, -2)}; float side_ = 0;
    [unroll] for (int i = 0; i < 4; ++i) { int2 n = clamp(p + near[i], 0, int2(outSize) - 1); if (off(real[n].rgb, c) < 0.03) side_ = max(side_, still[n]); }
    out0[p] = max(old - 0.05, side_ - 0.02);
}
bool uiAt(int2 p) {
    if (ON(MASK_UI)) return all(p >= 0) && all(p < int2(outSize)) && off(whole[p].rgb, real[p].rgb) > 0.01;
    return ON(GUESS_UI) && still[p] > 0.7;
}
// ---------------------------------------------------------------- una vez por frame real
// Lo visible: el borde de lo de adelante se ensancha un punto, porque su color ya viene mezclado con el fondo.
// shown.w: 0 limpio, 1 interfaz, 2-10 borde del lado de atrás (hacia dónde está lo de adelante), 12-20 borde del lado de adelante.
float side(int2 o) { return (o.x + 1) + (o.y + 1) * 3; }
int2 sideOf(float code) { int c = int(code) - (code > 11 ? 12 : 2); return int2(c % 3, c / 3) - 1; }
bool differ(int2 a, int2 b) { float2 v = (motion[a] - motion[b]) * outSize; return dot(v, v) > 0.25; }
[numthreads(8, 8, 1)] void prepare(uint3 id : SV_DispatchThreadID) {
    int2 t = id.xy, last = int2(inSize) - 1; if (any(t > last)) return;
    float d = depth[t], best = d, worst = d; int2 from = t, back = t, toFront = 0, toBack = 0; float code = 0;
    for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
        int2 p = clamp(t + int2(x, y), 0, last); float h = depth[p];
        if (h > best) { best = h; from = p; } if (h < worst) { worst = h; back = p; }
        if (h > d * kSame + kTiny) toFront += int2(x, y); if (h * kSame + kTiny < d) toBack += int2(x, y);
    }
    // Un borde solo importa si los dos lados se mueven distinto.
    if (best > d * kSame + kTiny && differ(from, t)) code = 2 + side(sign(toFront));
    else { best = d; from = t; if (worst * kSame + kTiny < d && differ(back, t)) code = 12 + side(sign(toBack)); }
    float2 uv = uvOf(from), own = motion[from] - (carried(uv, best, cam[0], cam[1], cam[2]) - uv), px = own * outSize;
    if (dot(px, px) < 0.36) own = 0;
    float ui = code;
    if (ON(GUESS_UI) || ON(MASK_UI)) {
        int2 a = int2(t / inSize * outSize), size = int2(ceil(outSize / inSize));
        for (int v = -1; v <= size.y; ++v) for (int u = -1; u <= size.x; ++u) if (uiAt(a + int2(u, v))) ui = 1;  // con un píxel de margen: al muestrear cerca se cuela su color
    }
    out0[t] = float4(best, own, ui);
}
[numthreads(8, 8, 1)] void clean(uint3 id : SV_DispatchThreadID) { splat[id.xy] = 0; splatBehind[id.xy] = 0; }
// 12 bits de profundidad, 1 de capa, y de dónde viene: hasta 511 puntos a los lados y 255 arriba o abajo.
uint pack(float d, uint layer, int2 offset) {
    if (any(abs(offset) > int2(511, 255))) return 0;
    return (max(f32tof16(d) >> 3, 1) << 20) | (layer << 19) | (uint(offset.x + 512) << 9) | uint(offset.y + 256);
}
int2 offsetOf(uint k) { return int2(k >> 9 & 1023, k & 511) - int2(512, 256); }
float depthOf(uint k) { uint v = k >> 20; return v <= 1 ? 0 : f16tof32(v << 3); }
void put(RWTexture2D<uint> to, int2 t, float2 at, float d, uint layer, bool onlyCovered) {
    int2 base = int2(floor(at)); float2 f = at - base;
    for (int i = 0; i < 4; ++i) {
        int2 o = int2(i & 1, i >> 1), p = base + o; float2 w = lerp(1 - f, f, o);
        if (w.x * w.y <= 0.05 || any(p < 0) || any(p >= int2(inSize))) continue;
        if (onlyCovered) { float4 s = shown[p]; if ((s.w < 0.5 || s.w > 1.5) && s.x <= d * kSame + kTiny) continue; }
        uint key = pack(d, layer, p - t); if (key) InterlockedMax(to[p], key);
    }
}
// Lo que se veía o estaba detrás en el frame anterior, y en este quedó tapado.
[numthreads(8, 8, 1)] void hide(uint3 id : SV_DispatchThreadID) {
    int2 t = id.xy; if (any(t >= int2(inSize)) || first) return;
    float2 uv = (t + 0.5) / inSize;
    float4 a = shownBefore[t], b = behind[t];
    // Solo puntos limpios: ni ensanchados ni con interfaz encima. depth de antes no hace falta: ensanchado = más cerca que su vecino.
    if (a.w < 0.5 || a.w > 11) put(splat, t, (carried(uv, a.x, cam[7], cam[8], cam[9]) - a.yz) * inSize - 0.5, a.x, 0, true);
    if (b.x >= 0) put(splat, t, (carried(uv, b.x, cam[7], cam[8], cam[9]) - b.yz) * inSize - 0.5, b.x, 1, true);
}
// Una clave con el vecino que cierra una grieta de un punto, y dónde está.
uint closed(int2 t, out int2 at) {
    at = t; uint k = landed[t]; if (k || !ON(CRACKS)) return k;
    static const int2 around4[4] = {int2(1, 0), int2(-1, 0), int2(0, 1), int2(0, -1)}; uint n[4];
    for (int i = 0; i < 4; ++i) n[i] = landed[t + around4[i]];
    int pick = n[0] && n[1] ? (n[0] < n[1] ? 0 : 1) : n[2] && n[3] ? (n[2] < n[3] ? 2 : 3) : -1; if (pick < 0) return 0;
    at = t + around4[pick]; return n[pick];
}
[numthreads(8, 8, 1)] void settle(uint3 id : SV_DispatchThreadID) {
    int2 t = id.xy; if (any(t >= int2(inSize))) return;
    int2 at; uint k = closed(t, at); if (!k) { out0[t] = float4(-1, 0, 0, 0); return; }
    int2 s = at - offsetOf(k); float4 g = (k >> 19 & 1) ? behind[s] : shownBefore[s];
    out0[t] = float4(g.x, g.yz, 1);
}
[numthreads(8, 8, 1)] void settleColor(uint3 id : SV_DispatchThreadID) {
    float2 p = id.xy + 0.5; int2 t = clamp(int2(p / outSize * inSize), 0, int2(inSize) - 1); int2 at; uint k = closed(t, at); if (!k) { out0[id.xy] = 0; return; }
    int2 s = at - offsetOf(k); bool deep = (k >> 19 & 1) != 0; float4 g = deep ? behind[s] : shownBefore[s]; float2 uv = (s + 0.5) / inSize;
    float2 q = p - (carried(uv, g.x, cam[7], cam[8], cam[9]) - uv - g.yz) * outSize;
    float4 c = deep ? behindColor.SampleLevel(lin, q / outSize, 0) : float4(sharp(before, q).rgb, 1);  // a = 1 donde hay algo: así las orillas no se mezclan con negro
    out0[id.xy] = c.a > 0.2 ? float4(c.rgb / c.a, 1) : float4(sharp(before, q).rgb, 1);
}
// ---------------------------------------------------------------- por cada imagen
// A dónde va un punto. Lo quieto en el mundo, con la cámara; lo que va por su cuenta (el arma, un personaje), recto en la pantalla.
float2 bend(float2 v, float2 w) { return -(follow(float3(v, 0), float3(w, 0), ahead).xy - v * ahead); }  // lo que se aparta de la recta
float2 moveOf(float2 uv, float d, float2 own, bool visible) {
    float2 world = carried(uv, d, cam[3], cam[4], cam[5]) - uv - own * ahead; if (dot(own, own) == 0) return world;
    float2 bentWorld = 0, bentScreen = 0;
    float2 past = carried(uv, d, cam[0], cam[1], cam[2]) - uv; float a = length(own * outSize), b = length(past * outSize);
    if (ON(CURVE_OWN) && visible && !first) {
        float2 mv = past + own; int2 was = clamp(int2((uv + mv) * inSize), 0, int2(inSize) - 1); float4 o = shownBefore[was];
        if ((o.w < 0.5 || o.w > 11) && o.x <= d * kLoose + kTiny && o.x * kLoose + kTiny >= d) {
            float2 mvBefore = motionBefore[was]; float limit = 0.5 * length(mv);
            bentWorld = bend(own, o.yz); bentScreen = bend(mv, mvBefore);
            bentWorld *= min(1, limit / (length(bentWorld) + 1e-6)); bentScreen *= min(1, limit / (length(bentScreen) + 1e-6));
        }
    }
    return lerp(world + bentWorld, -(past + own) * ahead + bentScreen, saturate(a / (b + 0.01)));
}
[numthreads(8, 8, 1)] void place(uint3 id : SV_DispatchThreadID) {
    int2 t = id.xy; if (any(t >= int2(inSize))) return;
    float4 a = shown[t], b = behind[t]; float2 uv = uvOf(t), mid = (t + 0.5) / inSize;
    float2 m = moveOf(uv, a.x, a.yz, true);
    outMoves[t] = m; if (a.w < 0.5 || a.w > 1.5) put(splat, t, t + m * inSize, a.x, 0, false);  // debajo de una letra no hay imagen que mover
    if (b.x < 0) { outMovesBehind[t] = 0; return; }
    m = moveOf(mid, b.x, b.yz, false);
    outMovesBehind[t] = m; put(splatBehind, t, t + m * inSize, b.x, 0, false);
}
float3 tint(float3 c, float3 with) { return ON(TINT) ? lerp(c, with, 0.7) : c; }
float3 beside(float2 p, float limit) {
    float2 ratio = outSize / inSize; int2 t = int2(p / ratio), dir = 0, last = int2(inSize) - 1; int at = 0; uint best = 0;
    static const int2 dirs[4] = {int2(1, 0), int2(-1, 0), int2(0, 1), int2(0, -1)};
    for (int k = 0; k < 4; ++k) for (int i = 1; i <= 40; i += i < 12 ? 1 : 3) {
        int2 s = t + dirs[k] * i; if (any(s < 0) || any(s > last)) break;
        uint key = landed[s]; if (!key || depthOf(key) > limit) continue;
        if (!best || depthOf(key) * kNear < depthOf(best) || (depthOf(key) <= depthOf(best) * kNear && i < at)) { best = key; at = i; dir = dirs[k]; }
        break;
    }
    if (!best) return tint(real[int2(p)].rgb, float3(1, 0, 0));
    int2 far = clamp(t + dir * (2 * at + 1), 0, last); uint there = landed[far]; float2 q = p + dir * (2 * at + 1) * ratio;
    if (!there || depthOf(there) > depthOf(best) * kSame + kTiny) { there = best; far = t + dir * at; q = p + dir * (at + 1) * ratio; }
    return tint(real.SampleLevel(lin, q / outSize - moves[far - offsetOf(there)], 0).rgb, float3(1, 0, 1));
}
bool fromBehind(float2 p, int2 t, float limit, out float3 c) {
    c = 0; if (!ON(MEMORY)) return false;
    static const int2 near[5] = {int2(0, 0), int2(1, 0), int2(-1, 0), int2(0, 1), int2(0, -1)};
    for (int i = 0; i < 5; ++i) {
        int2 n = t + near[i]; uint k = landedBehind[n]; if (any(n < 0) || !k || depthOf(k) > limit) continue;
        float2 q = p - movesBehind[n - offsetOf(k)] * outSize; if (any(q < 0) || any(q >= outSize)) continue;
        float4 got = behindColor.SampleLevel(lin, q / outSize, 0);
        if (got.a < 0.2) {  // ahí no se guardó nada porque en el real se ve
            float4 there = shown[texelOf(q)]; if ((there.w > 0.5 && there.w < 11.5) || there.x > depthOf(k) * kLoose + kTiny || there.x * kLoose + kTiny < depthOf(k)) continue;
            c = tint(real.SampleLevel(lin, q / outSize, 0).rgb, float3(0, 0, 1)); return true;
        }
        float d = behind[clamp(int2(q / outSize * inSize), 0, int2(inSize) - 1)].x; if (d >= 0 && (d > depthOf(k) * kLoose + kTiny || d * kLoose + kTiny < depthOf(k))) continue;
        c = tint(got.rgb / got.a, float3(0, 1, 0)); return true;
    }
    return false;
}
// De dónde vendría el punto p si se mueve como el que cayó en t, y si ahí de verdad está esa superficie.
// En un borde lo decide el color de ese píxel; soft: es de ahí, pero junto a algo de adelante, así que puede venir mezclado.
bool comesFrom(float2 p, int2 t, uint k, out float2 q, out bool soft) {
    float d = depthOf(k); soft = false; q = p - moves[t - offsetOf(k)] * outSize; if (any(q < 0) || any(q >= outSize)) return false;
    int2 at = texelOf(q); float4 there = shown[at]; float own = there.x; if (there.w > 0.5 && there.w < 1.5) return false;
    if (there.w > 1.5) {
        bool behindSide = there.w < 11; float2 step = sideOf(there.w) / inSize * (behindSide ? 1 : -1), uv = q / outSize;  // hacia lo de adelante
        float3 c = real.SampleLevel(lin, uv, 0).rgb, f = abs(real.SampleLevel(lin, uv + step, 0).rgb - c), b = abs(real.SampleLevel(lin, uv - step, 0).rgb - c);
        bool front = ON(BY_COLOR) ? behindSide ? dot(f, 1) * 2 <= dot(b, 1) : dot(f, 1) <= dot(b, 1) * 2 : true;  // en duda manda la profundidad
        if (!front) { own = behindSide ? depth[at] : depth[clamp(at + sideOf(there.w), 0, int2(inSize) - 1)]; soft = true; }
    }
    return own <= d * kLoose + kTiny && (!ON(TRY_NEAR) || own * kLoose + kTiny >= d);
}
// Lo fácil: hay superficie, su origen está limpio y es la misma. Lo demás (bordes, huecos) se apunta en una lista.
RWByteAddressBuffer list : register(u6);    // 0: cuántos; desde 4, dónde
RWByteAddressBuffer groups : register(u7);  // para despachar solo los que hay
groupshared uint found[64]; groupshared uint many;
[numthreads(8, 8, 1)] void easy(uint3 id : SV_DispatchThreadID, uint gi : SV_GroupIndex) {
    if (gi == 0) many = 0;
    GroupMemoryBarrierWithGroupSync();
    float2 p = id.xy + 0.5; int2 t = int2(p * (inSize / outSize)); uint k = landed[t]; bool good = false;
    if (ON(SPLIT_UI) && off(whole[id.xy].rgb, real[id.xy].rgb) > 0.01) { out0[id.xy] = float4(whole[id.xy].rgb, 1); good = true; }
    else if (ON(GUESS_UI | MASK_UI) && uiAt(id.xy)) { out0[id.xy] = float4(real[id.xy].rgb, 1); good = true; }
    else if (k) {
        float d = depthOf(k); float2 q = p - moves[t - offsetOf(k)] * outSize; float4 there = shown[texelOf(q)];
        good = all(q >= 0) && all(q < outSize) && there.w < 0.5 && there.x <= d * kLoose + kTiny && there.x * kLoose + kTiny >= d;
        if (good) out0[id.xy] = float4(sharp(real, q).rgb, 1);
    }
    if (!good) { uint at; InterlockedAdd(many, 1, at); found[at] = id.x | id.y << 16; }
    GroupMemoryBarrierWithGroupSync();
    if (gi == 0 && many) { uint at; list.InterlockedAdd(0, many, at); for (uint i = 0; i < many; ++i) list.Store(4 + (at + i) * 4, found[i]); }
}
void finish(uint2 id) {
    float2 p = id + 0.5; int2 t = clamp(int2(p / outSize * inSize), 0, int2(inSize) - 1); float3 c = 0;
    if (ON(4096)) { float4 b = behindColor[id]; float w = shown[t].w; out0[id] = float4(id.y % 20 < 7 ? (b.a > 0 ? float3(0, 1, 0) : float3(0.3, 0, 0)) : id.y % 20 < 14 ? (behind[t].x >= 0 ? float3(1, 1, 0) : float3(0.3, 0, 0)) : w > 11 ? float3(1, 0, 0) : w > 1 ? float3(0, 0, 1) : real[id].rgb, 1); return; }
    if (ON(8192)) { uint x = landed[t], y = landedBehind[t]; out0[id] = float4(id.y % 20 < 10 ? (x ? float3(saturate(depthOf(x) * 10), 0.3, 0) : 0) : (y ? float3(0, 1, 0) : 0), 1); return; }
    if (ON(SPLIT_UI) && off(whole[id].rgb, real[id].rgb) > 0.01) { out0[id] = float4(whole[id].rgb, 1); return; }
    if (ON(GUESS_UI | MASK_UI) && uiAt(id)) { out0[id] = float4(real[id].rgb, 1); return; }
    int2 from; uint k = closed(t, from); bool good = false, soft = false; float limit = 1e9; float2 q = 0;
    if (k) {
        float d = depthOf(k); limit = d * kLoose + kTiny; good = comesFrom(p, from, k, q, soft);
        if (!good && ON(TRY_NEAR)) {
            static const int2 around8[8] = {int2(1, 0), int2(-1, 0), int2(0, 1), int2(0, -1), int2(2, 0), int2(-2, 0), int2(0, 2), int2(0, -2)}; float best = -1;
            for (int i = 0; i < 8; ++i) {
                int2 n = t + around8[i]; uint other = landed[n]; if (any(n < 0) || any(n >= int2(inSize)) || !other || depthOf(other) <= best) continue;
                float2 maybe; bool s; if (comesFrom(p, n, other, maybe, s)) { best = depthOf(other); q = maybe; soft = s; good = true; }
                else limit = min(limit, depthOf(other) * kLoose + kTiny);
            }
        }
    }
    if (!good || soft) { bool found = fromBehind(p, t, limit, c); if (!found) c = good ? sharp(real, q).rgb : beside(p, limit); }  // en HLSL && no se salta el segundo lado
    else c = sharp(real, q).rgb;
    out0[id] = float4(c, 1);
}
[numthreads(8, 8, 1)] void gather(uint3 id : SV_DispatchThreadID) { finish(id.xy); }
[numthreads(1, 1, 1)] void reset(uint3 id : SV_DispatchThreadID) { list.Store(0, 0); }
[numthreads(1, 1, 1)] void count(uint3 id : SV_DispatchThreadID) { groups.Store3(0, uint3((list.Load(0) + 63) / 64, 1, 1)); }
[numthreads(64, 1, 1)] void hard(uint3 id : SV_DispatchThreadID) { if (id.x < list.Load(0)) { uint k = list.Load(4 + id.x * 4); finish(uint2(k & 0xffff, k >> 16)); } }
