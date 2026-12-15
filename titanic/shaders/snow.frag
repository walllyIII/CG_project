#version 460 core
// Marine snow sprite (additive). Sharp flakes get a peaked profile, defocused ones
// a flat disc with a soft rim; both integrate to the same energy.
in vec3 vColor;
in vec2 vLocal;
in float vHalfLength;
in float vSoft;
layout(location = 0) out vec4 oColor;

void main() {
    float dx = max(abs(vLocal.x) - vHalfLength, 0.0);
    float d = length(vec2(dx, vLocal.y));
    if (d >= 1.0) discard;
    float peaked = 4.07 * exp(-4.0 * d * d);                 // mean over the unit disc = 1
    float disc = 1.16 * (1.0 - smoothstep(0.80, 1.0, d));    // mean over the unit disc ~ 1
    oColor = vec4(vColor * mix(peaked, disc, vSoft), 1.0);
}
