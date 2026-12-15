#version 460 core
// =============================================================================
// gtao_apply.frag - depth-aware bilateral upsample of the half-resolution AO and
// multiplication into the HDR scene. Full resolution, one pass: 4 depth-weighted taps of
// the half-res AO, reconstructed from the full-res depth (no extra G-buffer).
// =============================================================================
in vec2 vUv;
layout(location = 0) out vec4 oColor;

uniform sampler2D uScene;
uniform sampler2D uAo;
uniform sampler2D uDepth;
uniform vec2 uFullRes;
uniform vec2 uHalfRes;
uniform float uStrength;

void main() {
    float d0 = texture(uDepth, vUv).r;
    vec2 halfCoord = vUv * uFullRes * 0.5 - 0.5;
    vec2 base = floor(halfCoord);
    vec2 f = halfCoord - base;

    float sum = 0.0;
    float weightSum = 0.0;
    for (int y = 0; y <= 1; ++y) {
        for (int x = 0; x <= 1; ++x) {
            vec2 p = clamp(base + vec2(float(x), float(y)), vec2(0.0), uHalfRes - 1.0);
            vec2 uvH = (p + 0.5) / uHalfRes;
            float d = texture(uDepth, uvH).r;
            // Bilateral weight: no mixing across depth discontinuities.
            float depthWeight = 1.0 / (1.0 + abs(d - d0) * 400.0);
            float bilinear = (x == 0 ? 1.0 - f.x : f.x) * (y == 0 ? 1.0 - f.y : f.y);
            float w = depthWeight * bilinear + 1e-5;
            sum += texture(uAo, uvH).r * w;
            weightSum += w;
        }
    }
    float ao = sum / max(weightSum, 1e-5);
    vec3 scene = texture(uScene, vUv).rgb;
    oColor = vec4(scene * mix(1.0, ao, clamp(uStrength, 0.0, 1.0)), 1.0);
}
