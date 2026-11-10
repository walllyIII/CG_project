#version 460 core
// Final post stage. Order: expose -> (ACES fitted RRT+ODT | raw clamp) -> bloom add
// (display-linear, already thresholded against exposure-normalised HDR) -> spherical
// ROV port vignette (cos^4) -> sensor grain (amplitude rises as the signal falls, the
// signature of a high-gain deep-sea camera) -> exact sRGB transfer. sRGB is applied HERE
// and exactly once; this pass writes an RGBA8 target and FRAMEBUFFER_SRGB stays disabled.
in vec2 vUv;
out vec4 fragColor;

uniform sampler2D uHdr;
uniform sampler2D uBloom;
uniform float uExposureScale;    // 2^EV * calibration constant
uniform int uTonemapOn;
uniform int uBloomOn;
uniform float uBloomStrength;
uniform int uVignetteOn;
uniform float uVignettePort;     // cos^4 port falloff coefficient
uniform int uGrainOn;
uniform float uGrainStrength;    // display-linear amplitude reached in the shadows
uniform float uGrainShadowLuma;  // luma below which grain reaches full amplitude
uniform float uFrame;            // frame counter -> noise decorrelates every frame

// --- ACES (Stephen Hill fitted RRT+ODT, linear sRGB in / linear sRGB out) --------------
const mat3 ACESInputMat = mat3(
    0.59719, 0.07600, 0.02840,
    0.35458, 0.90834, 0.13383,
    0.04823, 0.01566, 0.83777);
const mat3 ACESOutputMat = mat3(
     1.60475, -0.10208, -0.00327,
    -0.53108,  1.10813, -0.07276,
    -0.07367, -0.00605,  1.07602);

vec3 rrtAndOdtFit(vec3 v) {
    vec3 a = v * (v + 0.0245786) - 0.000090537;
    vec3 b = v * (0.983729 * v + 0.4329510) + 0.238081;
    return a / b;
}

vec3 acesFitted(vec3 color) {
    color = ACESInputMat * color;
    color = rrtAndOdtFit(color);
    color = ACESOutputMat * color;
    return clamp(color, 0.0, 1.0);
}

// --- exact piecewise sRGB transfer (IEC 61966-2-1) ------------------------------------
vec3 linearToSrgb(vec3 c) {
    c = clamp(c, 0.0, 1.0);
    vec3 lo = c * 12.92;
    vec3 hi = 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055;
    return mix(lo, hi, step(vec3(0.0031308), c));
}

// --- integer hash noise: frame-varying sensor grain -----------------------------------
uint hashUint(uint x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

float hash01(uvec3 v) {
    uint h = hashUint(v.x) ^ hashUint(v.y + 0x9e3779b9U) ^ hashUint(v.z + 0x85ebca6bU);
    return float(h) * (1.0 / 4294967295.0);
}

void main() {
    vec3 exposed = texture(uHdr, vUv).rgb * uExposureScale;

    // ACES compresses the highlights; with tonemapping off we show the raw clipping the
    // poor sensor would otherwise produce (HDR * exposure clamped to display white).
    vec3 color = (uTonemapOn != 0) ? acesFitted(exposed) : clamp(exposed, 0.0, 1.0);

    // Lens/sensor veiling glare: added in display-linear space after the tone curve so the
    // 0.04 strength stays a whisper around highlights instead of fogging the water.
    if (uBloomOn != 0) {
        color += texture(uBloom, vUv).rgb * uBloomStrength;
    }

    if (uVignetteOn != 0) {
        // Spherical camera port: incidence angle grows toward the frame corners, so the
        // transmitted radiance follows cos^4(theta). 1 + k*r^2 is tan^2 of that angle.
        vec2 q = vUv - 0.5;
        float r2 = 4.0 * dot(q, q);                    // 0 centre .. 2 at a 16:9 corner
        float cosTheta2 = 1.0 / (1.0 + uVignettePort * r2);
        color *= cosTheta2 * cosTheta2;
    }

    if (uGrainOn != 0) {
        // Sensor/read noise is amplified by the exposure gain, so it is far more visible in
        // the near-black water than on the lit wreck: amplitude rises as luma falls.
        float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
        float shadow = 1.0 - smoothstep(0.0, uGrainShadowLuma, luma);
        float amplitude = uGrainStrength * mix(0.35, 1.0, shadow);
        uvec2 pixel = uvec2(gl_FragCoord.xy);
        uint frame = uint(uFrame);
        float g0 = hash01(uvec3(pixel, frame));
        float g1 = hash01(uvec3(pixel + uvec2(7919U, 104729U), frame + 1U));
        float grain = g0 + g1 - 1.0;                   // triangular PDF, film-like
        color += grain * amplitude;
    }

    fragColor = vec4(linearToSrgb(color), 1.0);
}
