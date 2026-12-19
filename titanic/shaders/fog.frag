#version 460 core
// =============================================================================
// fog.frag - single scattering of the lamp beams by suspended particles.
// Rendered at half resolution. For every pixel we march the view ray with
// log-spaced, per-frame-jittered steps and gather, per lamp,
//     scatter * phase(angle) * I * cone / r^2 * shadow * T(lamp -> point -> lens)
// This is what makes the beams visible, veils distant plating in blue-green haze
// and - when the lamps sit next to the lens - produces the infamous backscatter.
// Alpha stores the marched distance so the upsampler can be depth aware.
// =============================================================================
#include "common.glsl"

in vec2 vUv;
layout(location = 0) out vec4 oFog;

uniform sampler2D uDepth;        // full-resolution scene depth
uniform mat4 uInvViewProj;       // matches the depth buffer (jittered)
uniform vec3 uCameraPos;
uniform vec3 uScatter;           // band-averaged scattering coefficient (1/m)
uniform float uMaxDistance;      // beyond this the lamps contribute nothing visible
uniform int uFrameIndex;

// 16 log-spaced steps + a blue-noise dither of the first sample position. With the
// six-light rig that is 6 x 16 = 96 shadow taps per pixel at half resolution - the same
// budget as the old 3 x 32, but with twice the step resolution across each beam edge;
// the residual error is high-frequency and the temporal filter integrates it away.
#ifdef WL_BALANCED
#define FOG_STEPS 12
#else
#define FOG_STEPS 16
#endif
const float kStartDistance = 0.15f;

// Spatiotemporal blue-noise-ish dither: IGN is blue over the 3x3 neighbourhood (what the
// temporal filter wants) and the golden-ratio frame offset decorrelates successive frames.
float blueNoiseDither(vec2 pixel, int frame) {
    const float golden = 0.61803398875;
    float phase = fract(golden * float(frame % 64));
    return interleavedGradientNoise(pixel + vec2(5.588238, 3.117331) * float(frame % 64) +
                                    vec2(phase * 137.0, phase * 71.0));
}


void main() {
    float depth = texture(uDepth, vUv).r;
    vec4 world = uInvViewProj * vec4(vUv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    vec3 ray = world.xyz / world.w - uCameraPos;
    float sceneDist = length(ray);
    vec3 rd = ray / max(sceneDist, 1e-4);
    float tMax = min(sceneDist, uMaxDistance);

    vec3 inscatter = vec3(0.0);
    if (tMax > kStartDistance * 1.05) {
        float jitter = blueNoiseDither(gl_FragCoord.xy, uFrameIndex);
        float logRatio = log(tMax / kStartDistance);
        for (int s = 0; s < FOG_STEPS; ++s) {
            float u = (float(s) + jitter) / float(FOG_STEPS);
            float t = kStartDistance * exp(logRatio * u);
            float dt = t * logRatio / float(FOG_STEPS);
            vec3 P = uCameraPos + rd * t;
            for (int i = 0; i < MAX_LIGHTS; ++i) {
                if (uLightColor[i].w < 0.5) continue;
                vec3 toLight;
                float lightDist;
                vec3 E = lightIrradiance(i, P, toLight, lightDist);
                if (max(E.r, max(E.g, E.b)) < 1e-7) continue;
                float visible = shadowSimple(i, P);
                if (visible <= 0.0) continue;
                // Light travels along -toLight and is deflected toward the lens along -rd.
                float phase = waterPhase(dot(toLight, rd));
                inscatter += E * waterTransmittance(lightDist + t) * (visible * phase * dt);
            }
        }
    }
    oFog = vec4(inscatter * uScatter, tMax);
}