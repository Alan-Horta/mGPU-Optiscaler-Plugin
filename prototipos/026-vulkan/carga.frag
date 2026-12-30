#version 450
// Un juego de mentira: cuenta de sobra por pixel, distinta en cada frame.
layout(push_constant) uniform P { uint frame; uint loops; } p;
layout(location = 0) out vec4 color;
void main() {
    vec3 v = vec3(gl_FragCoord.xy * 0.001, float(p.frame % 1000u) * 0.01);
    for (uint i = 0u; i < p.loops; ++i) v = fract(sin(v.yzx * 1.7 + v) * 43.7585);
    color = vec4(v, 1);
}
