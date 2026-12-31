// Escena difícil: cuarto redondo con columnas, rejas, un personaje que camina, humo, sombra, arma y letras. Se sabe la
// imagen exacta en cualquier momento, también entre frames.
cbuffer C : register(b0) { float2 outSize; float2 inSize; float t; float speed; float ui; uint path; uint flags; float jx; float jy; float dt; };
// flags: 1 datos con jitter, 2 humo, 4 sombra, 8 rejas, 16 arma, 32 personaje sin vectores, 1024 pintar qué es cada cosa (dt: desde cuándo se ve)
RWTexture2D<float4> color : register(u0);
RWTexture2D<float> depth : register(u1);
RWTexture2D<float2> motion : register(u2);
static const float kTan = 0.5463;  // tan(1 rad / 2)
static const float kNear = 0.1;
float hash(float2 p) { p = frac(p * float2(0.1031, 0.1030)); p += dot(p, p.yx + 33.33); return frac((p.x + p.y) * p.x); }
float noise(float2 p) {
    float2 i = floor(p), f = frac(p); f = f * f * (3 - 2 * f);
    return lerp(lerp(hash(i), hash(i + float2(1, 0)), f.x), lerp(hash(i + float2(0, 1)), hash(i + 1), f.x), f.y);
}
float yawAt(float t) {
    float v = 0.04 * speed;
    if (path == 0) return v * t;
    if (path == 1) { float u = clamp(t - 12, 0, 1.5); return v * (min(t, 12) + u - u * u / 3); }
    if (path == 3) return 0.012 * speed * t;
    return 0;
}
float3 eyeAt(float t) {
    if (path == 2) return float3(0.07 * speed * t, 1.6, 0);
    if (path == 3) return float3(0, 1.6 + 0.02 * sin(t * 0.7), 0.10 * speed * t);
    return float3(0, 1.6, 0);
}
float3 personAt(float t) { float a = -0.35 + 0.055 * speed * t; return float3(sin(a) * 6, 1.0, cos(a) * 6); }
struct Cam { float3 eye, fwd, right; };
Cam camAt(float t) { float y = yawAt(t); Cam c; c.eye = eyeAt(t); c.fwd = float3(sin(y), 0, cos(y)); c.right = float3(cos(y), 0, -sin(y)); return c; }
float2 aspect() { return float2(kTan * outSize.x / outSize.y, kTan); }
float2 project(Cam c, float3 rel) {  // rel = punto - ojo; devuelve uv
    float z = max(dot(rel, c.fwd), 1e-4);
    float2 n = float2(dot(rel, c.right), rel.y) / z / aspect();
    return n * float2(0.5, -0.5) + 0.5;
}
struct Hit { float z; int id; float3 p; float3 c; };
void cylinder(float3 o, float3 d, float2 at, float r, out float n, out float f) {
    float2 e = o.xz - at; float a = dot(d.xz, d.xz), b = dot(e, d.xz), q = b * b - a * (dot(e, e) - r * r);
    n = f = -1; if (q < 0) return; q = sqrt(q); n = (-b - q) / a; f = (-b + q) / a;
}
Hit trace(float2 uv, float t) {
    Cam c = camAt(t);
    float2 n = (uv * 2 - 1) * float2(1, -1) * aspect();
    float3 d = c.fwd + c.right * n.x + float3(0, n.y, 0), o = c.eye;
    Hit h; h.z = 1e5; h.id = 0; h.p = o + d * 1e5; h.c = 0;
    float k0, k1;
    // 0 cielo
    float3 dn = normalize(d); float sky = noise(float2(atan2(dn.x, dn.z) * 9, dn.y * 14)) * 0.6 + noise(float2(atan2(dn.x, dn.z) * 40, dn.y * 60)) * 0.2;
    h.c = lerp(float3(0.35, 0.5, 0.8), float3(0.9, 0.9, 0.95), sky);
    // 1 pared
    cylinder(o, d, 0, 16, k0, k1);
    float3 p = o + d * k1;
    if (k1 > 0 && p.y < 4.5 && p.y > 0) {
        h.z = k1; h.id = 1; h.p = p;
        float2 b = float2(atan2(p.x, p.z) * 16, p.y) * float2(1.2, 2.5); b.x += 0.5 * fmod(floor(b.y), 2);
        float2 g = abs(frac(b) - 0.5); float grout = smoothstep(0.44, 0.47, max(g.x, g.y));
        h.c = lerp(float3(0.45, 0.25, 0.18) * (0.6 + 0.8 * hash(floor(b) + 7)), 0.55, grout) * (0.8 + 0.4 * noise(b * 6));
    }
    // 2 piso
    if (d.y < 0) {
        float k = -o.y / d.y; p = o + d * k;
        if (k < h.z) {
            h.z = k; h.id = 2; h.p = p;
            float2 b = p.xz * 1.5; float2 g = abs(frac(b) - 0.5);
            h.c = (0.25 + 0.35 * hash(floor(b)) * float3(1, 0.95, 0.8)) * (1 - 0.5 * smoothstep(0.46, 0.485, max(g.x, g.y))) * (0.85 + 0.3 * noise(p.xz * 14));
            if (flags & 4) { float2 s = p.xz - personAt(t).xz - float2(0.5, -0.4); h.c *= 1 - 0.6 * (1 - smoothstep(0.55, 0.8, length(s))); }
        }
    }
    // 3 columnas
    [loop] for (int i = 0; i < 9; ++i) {
        float a = -0.8 + i * 0.37, r = 6.5 + 2.5 * hash(float2(i, 3)); float2 at = float2(sin(a), cos(a)) * r;
        cylinder(o, d, at, 0.28, k0, k1);
        if (k0 > 0 && k0 < h.z) {
            p = o + d * k0; if (p.y < 0 || p.y > 4) continue;
            h.z = k0; h.id = 3; h.p = p; float2 q = (p.xz - at) / 0.28;
            h.c = float3(0.7, 0.68, 0.6) * (0.55 + 0.45 * saturate(dot(q, normalize(float2(-0.6, -0.8))))) * (0.75 + 0.4 * noise(float2(atan2(q.x, q.y) * 5, p.y * 7)));
        }
    }
    // 4 rejas: barras de 8 y de 2.6 px
    if (flags & 8) {
        cylinder(o, d, 0, 4.2, k0, k1); p = o + d * k1;
        if (k1 > 0 && k1 < h.z && p.y < 2.1 && p.y > 0) {
            float a = atan2(p.x, p.z) + 6.2832, m = fmod(a, 1.3);
            bool thick = m > 0.1 && m < 0.4, thin = m > 0.7 && m < 1.0;
            float w = thick ? 0.006 : 0.002, s = thick ? 0.03 : 0.018;
            if ((thick || thin) && fmod(a, s) < w) { h.z = k1; h.id = 4; h.p = p; h.c = float3(0.08, 0.09, 0.1) + 0.25 * step(0.93, frac(p.y * 3)); }
        }
    }
    // 5 personaje
    float3 s = personAt(t), e = o - s; float A = dot(d, d), B = dot(e, d), Q = B * B - A * (dot(e, e) - 0.64);
    if (Q > 0) {
        float k = (-B - sqrt(Q)) / A;
        if (k > 0 && k < h.z) {
            h.z = k; h.id = 5; h.p = o + d * k; float3 q = (h.p - s) / 0.8;
            float2 u = float2(atan2(q.x, q.z), asin(clamp(q.y, -1, 1))) * 4;
            h.c = lerp(float3(0.75, 0.15, 0.1), float3(0.9, 0.75, 0.2), step(0, sin(u.x * 3.1416) * sin(u.y * 3.1416))) * (0.45 + 0.55 * saturate(dot(q, normalize(float3(-0.5, 0.7, -0.5)))));
        }
    }
    // 6 arma, pegada a la cámara
    if (flags & 16) {
        float3 v = float3(n, 1), g = float3(0.34, -0.27, 0.6), x = -g; float3 r = float3(1, 1.6, 0.35); v *= r; x *= r;
        float A2 = dot(v, v), B2 = dot(x, v), Q2 = B2 * B2 - A2 * (dot(x, x) - 0.03);
        if (Q2 > 0) {
            float k = (-B2 - sqrt(Q2)) / A2;
            if (k > 0 && k < h.z) { h.z = k; h.id = 6; h.p = float3(n, 1) * k; float3 q = (x + v * k) / 0.173; h.c = float3(0.16, 0.17, 0.2) * (0.6 + 0.8 * saturate(q.y)) + 0.12 * step(0.8, frac(q.x * 4)); }
        }
    }
    return h;
}
float2 uvOf(Hit h, float now, float then) {  // dónde estaba (o estará) ese punto
    Cam c = camAt(then);
    if (h.id == 6) return h.p.xy / h.p.z / aspect() * float2(0.5, -0.5) + 0.5;
    if (h.id == 0) return project(c, h.p - camAt(now).eye);
    if (h.id == 5) return project(c, h.p - personAt(now) + personAt(then) - c.eye);
    return project(c, h.p - c.eye);
}
float smoke(float2 uv, float t, float z) {
    if (!(flags & 2)) return 0;
    Cam c = camAt(t); float2 n = (uv * 2 - 1) * float2(1, -1) * aspect(); float3 p = c.eye + (c.fwd + c.right * n.x + float3(0, n.y, 0)) * 5;
    float3 at = float3(sin(0.55), 0, cos(0.55)) * 5; float3 q = p - at; float r = length(float2(dot(q, c.right), (q.y - 1.6) * 0.6));
    if (z < 5) return 0;
    return saturate(1.1 - r * 1.1) * saturate(noise(float2(dot(q, c.right), q.y - t * 0.03) * 3 + 3) * 1.4 - 0.2) * 0.75;
}
float4 hud(float2 p) {
    if (all(p >= float2(200, 1240)) && all(p < float2(760, 1330))) { float2 c = (p - float2(200, 1240)) / float2(28, 45), g = floor(c), f = frac(c);
        float3x3 k = 0; bool on = f.x > 0.15 && f.x < 0.85 && f.y > 0.15 && f.y < 0.85 && hash(g * 13 + floor(f * float2(4, 5))) > 0.45; return float4(0.95, 0.95, 0.9, on); }
    if (all(p >= float2(1500, 200)) && all(p < float2(1940, 236))) { float2 c = (p - float2(1500, 200)) / float2(14, 18), f = frac(c);
        bool on = f.x > 0.1 && f.x < 0.9 && f.y > 0.1 && f.y < 0.9 && hash(floor(c) * 11 + floor(f * float2(4, 5))) > 0.5; return float4(1, 0.85, 0.3, on); }
    if (all(p >= float2(2700, 1290)) && all(p < float2(3240, 1330))) return float4(p.x < 3060 ? float3(0.2, 0.8, 0.3) : 0.05, 0.6);
    float2 m = abs(p - outSize / 2); if ((m.x < 1.5 && m.y < 16 && m.y > 5) || (m.y < 1.5 && m.x < 16 && m.x > 5)) return float4(1, 1, 1, 1);
    return 0;
}
[numthreads(8, 8, 1)] void paint(uint3 id : SV_DispatchThreadID) {
    float2 p = id.xy + 0.5;
    if (flags & 1024) {
        Hit h = trace(p / outSize, t); int what = h.id; bool fresh = false;
        float2 was = uvOf(h, t, dt); Hit b = trace(was, dt);
        if (any(was < 0) || any(was > 1)) what = 7;  // entró por la orilla
        else fresh = b.id != h.id || abs(b.z - h.z) > 0.25 * h.z;
        if (what != 7 && smoke(p / outSize, t, h.z) > 0.08) what = 8;
        if (ui > 0 && hud(p).a > 0) what = 9;
        color[id.xy] = float4((what * 2 + (fresh ? 1 : 0)) / 1023.0 * 16, 0, 0, 1);
        return;
    }
    float3 c = 0; float2 o[4] = {float2(-0.125, -0.375), float2(0.375, -0.125), float2(0.125, 0.375), float2(-0.375, 0.125)};
    [loop] for (int i = 0; i < 4; ++i) { float2 uv = (p + o[i]) / outSize; Hit h = trace(uv, t); c += lerp(h.c, float3(0.75, 0.75, 0.78), smoke(uv, t, h.z)) / 4; }
    if (ui > 0) { float4 u = hud(p); c = lerp(c, u.rgb, u.a); }
    color[id.xy] = float4(saturate(c), 1);
}
[numthreads(8, 8, 1)] void data(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= (uint2)inSize)) { depth[id.xy] = 1; motion[id.xy] = 0.3; return; }
    float2 uv = (id.xy + 0.5 + float2(jx, jy)) / inSize;
    Hit h = trace(uv, t);
    if (h.id == 5 && (flags & 32)) h.id = 1;
    depth[id.xy] = h.id == 0 ? 0 : kNear / h.z;
    motion[id.xy] = uvOf(h, t, t - 1) - uv;
}
