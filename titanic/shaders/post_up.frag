#version 460 core
// Progressive upsample of the image pyramid: out = thisLevel * weight + tent(lower).
// The per-level weights sum to 1, so the result is an energy-preserving glare
// kernel with a tight core and a long, faint skirt.
in vec2 vUv;
layout(location = 0) out vec4 oColor;

uniform sampler2D uLevel;        // same resolution as the target
uniform sampler2D uLower;        // next coarser level (already accumulated)
uniform vec2 uLowerTexel;
uniform float uLevelWeight;
uniform float uLowerScale;       // weight of the coarsest level on the first step, else 1

void main() {
    vec2 t = uLowerTexel;
    vec3 tent = texture(uLower, vUv).rgb * 4.0;
    tent += (texture(uLower, vUv + vec2(-t.x, 0.0)).rgb + texture(uLower, vUv + vec2(t.x, 0.0)).rgb +
             texture(uLower, vUv + vec2(0.0, -t.y)).rgb + texture(uLower, vUv + vec2(0.0, t.y)).rgb) * 2.0;
    tent += texture(uLower, vUv + vec2(-t.x, -t.y)).rgb + texture(uLower, vUv + vec2(t.x, -t.y)).rgb +
            texture(uLower, vUv + vec2(-t.x, t.y)).rgb + texture(uLower, vUv + vec2(t.x, t.y)).rgb;
    tent *= (1.0 / 16.0) * uLowerScale;
    oColor = vec4(texture(uLevel, vUv).rgb * uLevelWeight + tent, 1.0);
}
