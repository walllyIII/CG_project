#version 460 core
// =============================================================================
// post_tonemap.frag - the "camera": everything between the dome port and the
// video monitor.
//   lens      : slight barrel distortion + lateral chromatic aberration, glare
//               (bloom), natural vignetting
//   sensor    : exposure from the meter, gain-dependent shot/read noise
//   display   : AgX or ACES (default) tone mapping, display encoding, dither
// =============================================================================
in vec2 vUv;
layout(location = 0) out vec4 oColor;

uniform sampler2D uHdr;
uniform sampler2D uBloom;
uniform sampler2D uMeter;          // 1x1: adapted scene luminance
uniform vec2 uResolution;
uniform int uAutoExposure;
uniform float uManualExposure;     // exposure multiplier when auto exposure is off
uniform float uExposureComp;       // 2^EV compensation
uniform float uKey;                // the metered luminance is exposed to this value
uniform vec2 uExposureLimits;      // min / max multiplier (iris + gain range of the camera)
uniform int uTonemapper;           // 0 AgX, 1 ACES, 2 none (exposure + gamma only)
uniform int uBloomOn;
uniform float uBloomStrength;
uniform int uLensOn;
uniform int uVignetteOn;
uniform int uGrainOn;
uniform vec3 uWhiteBalance;        // channel gains already applied upstream (they amplify noise)
uniform int uFrame;
// W6 filmic grade (display-referred, after the tone mapper)
uniform int uGradeOn;
uniform float uGradeLift;
uniform float uGradeGamma;
uniform float uGradeGain;
uniform float uGradeTemperature;   // -1 cool ... +1 warm
uniform float uGradeSplit;         // teal shadows / amber highlights
// W6 lens flare: hexagonal ghosts mirrored through the frame centre
uniform int uFlareOn;
uniform float uFlareStrength;

// ---------------- AgX (Troy Sobotka), minimal implementation by B. Wrensch ----------------
vec3 agxContrast(vec3 x) {
    vec3 x2 = x * x;
    vec3 x4 = x2 * x2;
    return 15.5 * x4 * x2 - 40.14 * x4 * x + 31.96 * x4 - 6.868 * x2 * x + 0.4298 * x2 + 0.1191 * x - 0.00232;
}

vec3 agx(vec3 color) {
    const mat3 inset = mat3(0.842479062253094, 0.0423282422610123, 0.0423756549057051,
                            0.0784335999999992, 0.878468636469772, 0.0784336,
                            0.0792237451477643, 0.0791661274605434, 0.879142973793104);
    const mat3 outset = mat3(1.19687900512017, -0.0528968517574562, -0.0529716355144438,
                             -0.0980208811401368, 1.15190312990417, -0.0980434501171241,
                             -0.0989611768448433, -0.0989224130130392, 1.15107367264116);
    const float minEv = -12.47393;
    const float maxEv = 4.026069;
    color = inset * max(color, vec3(0.0));
    color = clamp(log2(max(color, vec3(1e-10))), minEv, maxEv);
    color = (color - minEv) / (maxEv - minEv);
    color = agxContrast(color);
    // Look: a little more contrast and saturation than the flat base rendering.
    float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
    color = pow(max(color, vec3(0.0)), vec3(1.16));
    color = luma + 1.14 * (color - luma);
    color = outset * color;
    return clamp(color, 0.0, 1.0);       // already display encoded (~2.2)
}

// ---------------- ACES (Stephen Hill's RRT + ODT fit) ----------------
vec3 acesFit(vec3 v) {
    vec3 a = v * (v + 0.0245786) - 0.000090537;
    vec3 b = v * (0.983729 * v + 0.4329510) + 0.238081;
    return a / b;
}

vec3 aces(vec3 color) {
    const mat3 inputMat = mat3(0.59719, 0.07600, 0.02840, 0.35458, 0.90834, 0.13383, 0.04823, 0.01566, 0.83777);
    const mat3 outputMat = mat3(1.60475, -0.10208, -0.00327, -0.53108, 1.10813, -0.07276, -0.07367, -0.00605, 1.07602);
    color = outputMat * acesFit(inputMat * color);
    return pow(clamp(color, 0.0, 1.0), vec3(1.0 / 2.2));
}

vec3 hash33(vec3 p3) {
    p3 = fract(p3 * vec3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yxz + 33.33);
    return fract((p3.xxy + p3.yxx) * p3.zyx);
}

void main() {
    float aspect = uResolution.x / uResolution.y;
    vec2 c = vUv - 0.5;
    vec2 ca = c * vec2(aspect, 1.0);
    float r2 = dot(ca, ca) / (0.25 * (aspect * aspect + 1.0));    // 0 centre .. 1 corners

    vec3 hdr;
    vec2 uvG = vUv;
    if (uLensOn != 0) {
        const float kBarrel = 0.045;
        const float kChroma = 0.0016;
        float base = (1.0 + kBarrel * r2) / (1.0 + kBarrel);
        uvG = 0.5 + c * base;
        vec2 uvR = 0.5 + c * base * (1.0 - kChroma * r2);
        vec2 uvB = 0.5 + c * base * (1.0 + kChroma * r2);
        hdr = vec3(texture(uHdr, uvR).r, texture(uHdr, uvG).g, texture(uHdr, uvB).b);
    } else {
        hdr = texture(uHdr, vUv).rgb;
    }
    if (uBloomOn != 0) hdr = mix(hdr, texture(uBloom, uvG).rgb, uBloomStrength);

    float exposure = uManualExposure;
    if (uAutoExposure != 0) {
        float metered = max(texelFetch(uMeter, ivec2(0), 0).r, 1e-7);
        exposure = clamp(uKey / metered, uExposureLimits.x, uExposureLimits.y);
    }
    exposure *= uExposureComp;

    vec3 color = hdr * exposure;
    if (uVignetteOn != 0) color *= 1.0 - 0.30 * pow(r2, 1.2);

    if (uGrainOn != 0) {
        // Photon shot noise grows with the signal, read noise with the analogue gain.
        vec3 n = hash33(vec3(gl_FragCoord.xy, float(uFrame % 1024))) +
                 hash33(vec3(gl_FragCoord.xy + 37.0, float((uFrame + 511) % 1024))) - 1.0;
        vec3 variance = min(color, vec3(1.0)) * exposure * 9.0e-6 + vec3(exposure * exposure * 1.2e-9);
        color += n * 2.45 * sqrt(variance) * uWhiteBalance;
        color = max(color, vec3(0.0));
    }

    vec3 display;
    if (uTonemapper == 0) display = agx(color);
    else if (uTonemapper == 1) display = aces(color);
    else display = pow(clamp(color, 0.0, 1.0), vec3(1.0 / 2.2));

    // ---- filmic grade: lift / gamma / gain + teal-amber split tone ---------------------
    if (uGradeOn != 0) {
        vec3 g = display;
        g = g * uGradeGain + uGradeLift * (1.0 - g);
        g = pow(max(g, vec3(0.0)), vec3(1.0 / max(uGradeGamma, 0.05)));
        float t = clamp(uGradeTemperature, -1.0, 1.0);
        g *= vec3(1.0 + 0.06 * t, 1.0, 1.0 - 0.06 * t);
        float l = dot(g, vec3(0.2126, 0.7152, 0.0722));
        vec3 shadowTint = vec3(-0.023, 0.012, 0.026) * smoothstep(0.0, 0.08, l);   // cool teal in the shadows
        vec3 highTint = vec3(0.055, 0.020, -0.030);     // warm amber in the highlights
        g += uGradeSplit * (shadowTint * (1.0 - smoothstep(0.0, 0.50, l)) +
                            highTint * smoothstep(0.40, 0.95, l));
        display = clamp(g, 0.0, 1.0);
    }

    // ---- lens flare: hexagonal ghosts of the bright pass mirrored through centre -----
    if (uFlareOn != 0 && uBloomOn != 0) {
        vec2 rel = vUv - 0.5;
        vec3 ghosts = vec3(0.0);
        for (int k = 1; k <= 3; ++k) {
            float scale = 1.0 + 0.45 * float(k);          // 1.45 / 1.9 / 2.35
            vec2 centreUv = 0.5 - rel * scale;
            vec3 ghost = vec3(0.0);
            for (int h = 0; h < 6; ++h) {
                float a = (float(h) + float(k)) * 1.04719755;   // 60 degree hexagon
                vec2 off = vec2(cos(a), sin(a)) * (0.012 + 0.006 * float(k));
                ghost += texture(uBloom, clamp(centreUv + off, vec2(0.002), vec2(0.998))).rgb;
            }
            ghost *= (1.0 / 6.0) * (0.55 - 0.12 * float(k));
            ghosts += ghost * (k == 2 ? vec3(0.55, 0.80, 1.0) : vec3(0.95, 0.85, 0.65));
        }
        display += ghosts * uFlareStrength;
        display = clamp(display, 0.0, 1.0);
    }

    // Triangular dither: no banding in the long dark gradients of open water.
    vec3 dither = hash33(vec3(gl_FragCoord.xy + 91.0, float(uFrame % 1024)));
    display += (dither.x + dither.y - 1.0) / 255.0;
    oColor = vec4(clamp(display, 0.0, 1.0), 1.0);
}