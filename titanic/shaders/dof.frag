#version 460 core
// =============================================================================
// dof.frag - thin-lens depth of field for the interaction camera (W6).
//
// Three passes in one program:
//   pass 0  full-res HDR + depth -> half-res colour with the circle of confusion in alpha
//   pass 1  half-res gather blur; near-field protection uses the *neighbour's* CoC so a
//           sharp foreground can never bleed into a defocused background (and vice versa
//           the background's colour cannot leak onto the in-focus subject)
//   pass 2  full-res composite: sharp HDR mixed with the upsampled blur by full-res CoC
//
// The CoC is physical up to the artistic scale: rel = |z - focus| / z (thin lens with the
// focus distance) times the aperture; the CPU switches the whole effect off unless the
// camera is doing near work (< ~3.5 m), which is what makes the close-up shots read like
// footage from a real lens instead of a game.
// =============================================================================
in vec2 vUv;
layout(location = 0) out vec4 oColor;

uniform int uPass;
uniform sampler2D uScene;      // pass 0/2: full-res HDR;  pass 1: unused
uniform sampler2D uDepth;      // full-res scene depth
uniform sampler2D uHalf;       // pass 1: half-res (rgb + coc)
uniform sampler2D uBlur;       // pass 2: half-res blurred colour
uniform vec2 uFullRes;
uniform float uNear;
uniform float uFar;
uniform float uFocus;          // metres
uniform float uAperture;       // artistic blur scale
uniform float uMaxCoc;         // full-resolution pixels at the maximum
uniform int uFrameIndex;

float linearDepth(float d) {
    return uNear * uFar / max(uFar - d * (uFar - uNear), 1e-4);
}

// Normalised circle of confusion: 0 = in focus, 1 = fully defocused.
float cocNorm(float z) {
    float rel = abs(z - uFocus) / max(z, 0.05);
    return clamp(rel * uAperture, 0.0, 1.0);
}

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

void main() {
    if (uPass == 0) {
        // Plain 2x2 downsample; alpha carries the CoC of the *centre* sample. Sharp
        // texels therefore keep their CoC at 0 and never contribute to the blur field
        // (pass 1 weights taps by alpha), which keeps a bright in-focus subject out of
        // the blurred background.
        vec2 texel = 1.0 / uFullRes;
        vec3 color = texture(uScene, vUv + texel * vec2(-0.5, -0.5)).rgb +
                     texture(uScene, vUv + texel * vec2(0.5, -0.5)).rgb +
                     texture(uScene, vUv + texel * vec2(-0.5, 0.5)).rgb +
                     texture(uScene, vUv + texel * vec2(0.5, 0.5)).rgb;
        color *= 0.25;
        float z = linearDepth(texture(uDepth, vUv).r);
        oColor = vec4(color, cocNorm(z));
    } else if (uPass == 1) {
        vec4 centre = texture(uHalf, vUv);
        if (centre.a < 0.002) {
            oColor = centre;
            return;
        }
        // Hexagonal aperture: three rings of six taps (18 in total) so bright speculars
        // become hexagonal bokeh instead of round discs. Rotation is dithered per pixel
        // and per frame - the temporal filter averages the tap pattern away.
        float rotation = 6.2831853 * hash12(gl_FragCoord.xy + float(uFrameIndex % 64) * 17.0);
        float radius = centre.a * uMaxCoc * 0.5;
        vec2 texel = 1.0 / (uFullRes * 0.5);
        vec3 sum = centre.rgb;
        float weightSum = 1.0;
        for (int ring = 1; ring <= 3; ++ring) {
            float ringRadius = radius * (float(ring) / 3.0);
            float ringAngle = float(ring) * 0.5235988 + rotation;   // 30 degree ring offset
            for (int k = 0; k < 6; ++k) {
                float angle = ringAngle + float(k) * 1.04719755;
                vec2 uv = clamp(vUv + vec2(cos(angle), sin(angle)) * ringRadius * texel,
                                vec2(0.001), vec2(0.999));
                vec4 tap = texture(uHalf, uv);
                // Only defocused neighbours contribute: sharp foreground stays out of the
                // background's blur (the classic "near-field protection" of a gather blur).
                float w = clamp(tap.a * 4.0, 0.0, 1.0);
                sum += tap.rgb * w;
                weightSum += w;
            }
        }
        oColor = vec4(sum / max(weightSum, 1e-3), centre.a);
    } else {
        float z = linearDepth(texture(uDepth, vUv).r);
        float coc = cocNorm(z);
        vec3 sharp = texture(uScene, vUv).rgb;
        // Depth-aware upsample of the half-res blur field: weight each tap by its CoC so
        // the sharp subject's texels cannot leak bright colour into the defocused
        // background (that is what creates halos around an in-focus subject).
        vec2 halfRes = uFullRes * 0.5;
        vec2 coord = vUv * halfRes - 0.5;
        vec2 base = floor(coord);
        vec2 f = coord - base;
        vec3 blurSum = vec3(0.0);
        float weightSum = 0.0;
        for (int y = 0; y <= 1; ++y) {
            for (int x = 0; x <= 1; ++x) {
                vec2 p = clamp(base + vec2(float(x), float(y)), vec2(0.0), halfRes - 1.0);
                vec4 tap = texture(uBlur, (p + 0.5) / halfRes);
                float w = tap.a * (x == 0 ? 1.0 - f.x : f.x) * (y == 0 ? 1.0 - f.y : f.y);
                blurSum += tap.rgb * w;
                weightSum += w;
            }
        }
        vec3 blurred = weightSum > 0.02 ? blurSum / weightSum : sharp;
        float mixAmount = smoothstep(0.12, 0.55, coc);
        oColor = vec4(mix(sharp, blurred, mixAmount), 1.0);
    }
}