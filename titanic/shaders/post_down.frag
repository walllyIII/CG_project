#version 460 core
// 13-tap downsample (Jimenez, "Next Generation Post Processing in Call of Duty: AW").
// Builds an un-thresholded image pyramid that serves both the lens-glare bloom and
// the exposure meter. The first level is sanitised and firefly-suppressed (Karis).
in vec2 vUv;
layout(location = 0) out vec4 oColor;

uniform sampler2D uSource;
uniform vec2 uSourceTexel;
uniform int uFirst;

vec3 fetch(vec2 offset) {
    vec3 c = texture(uSource, vUv + offset * uSourceTexel).rgb;
    if (uFirst != 0) {
        if (any(isnan(c)) || any(isinf(c))) c = vec3(0.0);
        c = clamp(c, vec3(0.0), vec3(2000.0));
    }
    return c;
}

float karis(vec3 c) { return 1.0 / (1.0 + dot(c, vec3(0.2126, 0.7152, 0.0722))); }

void main() {
    vec3 a = fetch(vec2(-2.0, 2.0));
    vec3 b = fetch(vec2(0.0, 2.0));
    vec3 c = fetch(vec2(2.0, 2.0));
    vec3 d = fetch(vec2(-2.0, 0.0));
    vec3 e = fetch(vec2(0.0, 0.0));
    vec3 f = fetch(vec2(2.0, 0.0));
    vec3 g = fetch(vec2(-2.0, -2.0));
    vec3 h = fetch(vec2(0.0, -2.0));
    vec3 i = fetch(vec2(2.0, -2.0));
    vec3 j = fetch(vec2(-1.0, 1.0));
    vec3 k = fetch(vec2(1.0, 1.0));
    vec3 l = fetch(vec2(-1.0, -1.0));
    vec3 m = fetch(vec2(1.0, -1.0));

    vec3 result;
    if (uFirst != 0) {
        vec3 g0 = (a + b + d + e) * 0.25;
        vec3 g1 = (b + c + e + f) * 0.25;
        vec3 g2 = (d + e + g + h) * 0.25;
        vec3 g3 = (e + f + h + i) * 0.25;
        vec3 g4 = (j + k + l + m) * 0.25;
        float w0 = 0.125 * karis(g0);
        float w1 = 0.125 * karis(g1);
        float w2 = 0.125 * karis(g2);
        float w3 = 0.125 * karis(g3);
        float w4 = 0.5 * karis(g4);
        result = (g0 * w0 + g1 * w1 + g2 * w2 + g3 * w3 + g4 * w4) / (w0 + w1 + w2 + w3 + w4);
    } else {
        result = e * 0.125 + (a + c + g + i) * 0.03125 + (b + d + f + h) * 0.0625 + (j + k + l + m) * 0.125;
    }
    oColor = vec4(max(result, vec3(0.0)), 1.0);
}
