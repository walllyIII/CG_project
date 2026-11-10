#version 460 core
// Renderer fallback until the full post chain is ready. Also the reference for the
// final image contract: linear HDR -> exposure -> ACES -> vignette+grain -> sRGB (once).
in vec2 vUv;
out vec4 fragColor;

uniform sampler2D uHdr;
uniform float uExposure;
uniform int uTonemap;
uniform int uVignette;
uniform int uGrain;
uniform float uTime;

const mat3 ACESInputMat = mat3(
    0.59719, 0.07600, 0.02840,
    0.35458, 0.90834, 0.13383,
    0.04823, 0.01566, 0.83777);
const mat3 ACESOutputMat = mat3(
     1.60475, -0.10208, -0.00327,
    -0.53108,  1.10813, -0.07276,
    -0.07367, -0.00605,  1.07602);

vec3 RRTAndODTFit(vec3 v) {
    vec3 a = v * (v + 0.0245786) - 0.000090537;
    vec3 b = v * (0.983729 * v + 0.4329510) + 0.238081;
    return a / b;
}
vec3 acesFitted(vec3 color) {
    color = ACESInputMat * color;
    color = RRTAndODTFit(color);
    color = ACESOutputMat * color;
    return clamp(color, 0.0, 1.0);
}
vec3 linearToSrgb(vec3 c) {
    c = clamp(c, 0.0, 1.0);
    return mix(1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, c * 12.92, step(c, vec3(0.0031308)));
}
float hash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}
void main() {
    vec3 hdr = texture(uHdr, vUv).rgb * uExposure;
    vec3 color = uTonemap != 0 ? acesFitted(hdr) : clamp(hdr, 0.0, 1.0);
    if (uVignette != 0) {
        vec2 q = vUv - 0.5;
        color *= 1.0 - 0.28 * dot(q, q);
    }
    if (uGrain != 0) {
        float g = hash(vUv * vec2(1920.0, 1080.0) + uTime * 60.0) - 0.5;
        color += g * 0.012;
    }
    fragColor = vec4(linearToSrgb(color), 1.0);
}
