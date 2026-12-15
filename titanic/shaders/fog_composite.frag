#version 460 core
// Adds the half-resolution in-scatter to the opaque scene with a depth-aware
// (joint bilateral) 2x2 upsample, so haze never bleeds across the silhouette of a
// rail or a rusticle. Also applies the camera white balance: from here on the
// pipeline works in the camera's white-balanced linear space.
in vec2 vUv;
layout(location = 0) out vec4 oColor;

uniform sampler2D uScene;
uniform sampler2D uFog;          // rgb in-scatter, a = marched distance
uniform sampler2D uDepth;
uniform mat4 uInvViewProj;
uniform vec3 uCameraPos;
uniform vec3 uWhiteBalance;
uniform float uMaxDistance;
uniform int uFogOn;

void main() {
    vec3 scene = texture(uScene, vUv).rgb;
    vec3 fog = vec3(0.0);
    if (uFogOn != 0) {
        float depth = texture(uDepth, vUv).r;
        vec4 world = uInvViewProj * vec4(vUv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
        float dist = min(length(world.xyz / world.w - uCameraPos), uMaxDistance);

        ivec2 fogSize = textureSize(uFog, 0);
        vec2 st = vUv * vec2(fogSize) - 0.5;
        ivec2 base = ivec2(floor(st));
        vec2 f = st - vec2(base);
        float weightSum = 0.0;
        for (int j = 0; j < 2; ++j) {
            for (int i = 0; i < 2; ++i) {
                ivec2 p = clamp(base + ivec2(i, j), ivec2(0), fogSize - 1);
                vec4 s = texelFetch(uFog, p, 0);
                float wb = (i == 0 ? 1.0 - f.x : f.x) * (j == 0 ? 1.0 - f.y : f.y);
                float wd = 1.0 / (0.03 + abs(s.a - dist) / max(dist, 0.2));
                float w = max(wb, 0.02) * wd;
                fog += s.rgb * w;
                weightSum += w;
            }
        }
        fog /= max(weightSum, 1e-6);
    }
    oColor = vec4(max((scene + fog) * uWhiteBalance, vec3(0.0)), 1.0);
}
