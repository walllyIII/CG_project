#version 460 core
// =============================================================================
// probe_bake.frag - visualisation for the SH irradiance probe grid: four horizontal
// slices through the 120 m bake volume, coloured by the baked ambient (up-facing
// normal), with the analytic bow cross-section drawn in as a dark silhouette so the
// field can be judged against the hull. Used by the standalone bake/preview harness
// (build-w2-probe/preview) and available as an in-engine debug pass.
//   panel 0: lowest slice, 1..3: progressively higher (uSliceY).
// =============================================================================
#include "probe_gi.glsl"

in vec2 vUv;
layout(location = 0) out vec4 oColor;

uniform vec4 uSliceY;          // four slice heights (world y)
uniform float uAmbientScale;   // exposure for the heat colour
uniform int uShowHull;         // draw the analytic hull cross-section

// --- analytic bow cross-section (mirrors scene/hull.hpp hull::shape) ---------
float waterHalf(float t) {
    return t <= 0.0 ? 0.0 : 14.1 * pow(1.0 - exp(-t / 34.0), 1.6);
}
float deckHalf(float t) {
    return t <= 0.0 ? 0.0 : 14.1 * (1.0 - exp(-t / 24.0));
}
float stemS(float y) {
    return 2.6 * clamp((12.0 - y) / 30.0, 0.0, 1.0);
}
float keelY(float s) {
    return -18.0 + 15.0 * (1.0 - exp(-max(0.0, s - 2.6) / 16.0));
}
float shellTop(float s) {
    return s < 34.0 ? (11.95 - 0.0140 * s) : (9.904 + 0.0025 * max(0.0, s - 34.0));
}
float halfWidthAt(float s, float y) {
    float t = s - stemS(y);
    if (t <= 0.0) return 0.0;
    float bw = waterHalf(t);
    if (y >= 1.0) {
        float v = clamp((y - 1.0) / (12.2 - 1.0), 0.0, 1.0);
        return bw + (deckHalf(t) - bw) * (v * (0.45 + 0.55 * v));
    }
    float ky = keelY(s);
    float u = clamp((y - ky) / max(0.5, 1.0 - ky), 0.0, 1.0);
    float full = pow(clamp(s / 110.0, 0.0, 1.0), 0.8);
    float inv = 1.0 - u;
    return bw * mix(u, 1.0 - inv * inv * inv, full);
}

// 1 inside the hull cross-section at world point P, 0 outside.
float hullMask(vec3 P) {
    float s = P.z + 6.0;
    if (s < 0.0 || s > 151.0) return 0.0;
    if (P.y < -2.5 || P.y > shellTop(s)) return 0.0;
    return abs(P.x) < halfWidthAt(s, P.y) ? 1.0 : 0.0;
}

void main() {
    vec2 panelUv = fract(vUv * 2.0);
    ivec2 panel = ivec2(floor(vUv * 2.0));
    int index = panel.x + panel.y * 2;
    float sliceY = uSliceY[index];

    vec3 P = vec3(uProbeMin.x + panelUv.x * uProbeSize.x,
                  sliceY,
                  uProbeMin.z + panelUv.y * uProbeSize.z);

    vec3 ambient = probeAmbient(P, vec3(0.0, 1.0, 0.0));
    vec3 color = 1.0 - exp(-ambient * uAmbientScale);

    // 10 m grid so the field is readable.
    vec2 grid = abs(fract(P.xz / 10.0) - 0.5);
    float line = smoothstep(0.47, 0.5, max(grid.x, grid.y));
    color = mix(color, color * 0.35 + vec3(0.02, 0.03, 0.05), line * 0.7);

    if (uShowHull != 0) {
        float inside = hullMask(P);
        // dark steel silhouette + a faint rim so the outline reads
        color = mix(color, vec3(0.012, 0.013, 0.016), inside * 0.92);
    }

    // panel border
    float border = step(panelUv.x, 0.004) + step(0.996, panelUv.x) +
                   step(panelUv.y, 0.004) + step(0.996, panelUv.y);
    color = mix(color, vec3(0.004), clamp(border, 0.0, 1.0));

    oColor = vec4(pow(max(color, vec3(0.0)), vec3(1.0 / 2.2)), 1.0);
}
