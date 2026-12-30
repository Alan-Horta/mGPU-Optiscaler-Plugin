#version 450
// Una profundidad distinta en cada pixel, repetible para compararla.
layout(push_constant) uniform P { uint frame; uint loops; } p;
void main() {
    uvec2 at = uvec2(gl_FragCoord.xy);
    uint x = (at.x * 73856093u) ^ (at.y * 19349663u) ^ (p.frame * 83492791u);
    gl_FragDepth = float(x & 0xFFFFFFu) / 16777216.0;
}
