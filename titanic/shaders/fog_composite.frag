#version 460 core
// Depth-aware bilateral up-sample of the half-res fog target + composite.
//   dst = sceneHdr + scatter   (ADDITIVE: the opaque pass already applied exp(-sigma_t*d))
// Taps of the low-res fog buffer are weighted by their bilinear weight and by how
// well the scene depth at that tap matches the current pixel depth, so in-scatter
// does not bleed across silhouettes (no halos around railings / the hull edge).
in vec2 vUv;
out vec4 fragColor;

uniform sampler2D uSceneHdr;
uniform sampler2D uFog;
uniform sampler2D uSceneDepth;
uniform vec3 uSigmaT;
uniform float uNear;
uniform float uFar;
uniform float uMaxDist;
uniform int uApplyTransmittance;

float linearize(float d) {
    float z = d * 2.0 - 1.0;
    return 2.0 * uNear * uFar / (uFar + uNear - z * (uFar - uNear));
}

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec3 scene = texelFetch(uSceneHdr, pixel, 0).rgb;
    float dCenter = linearize(texelFetch(uSceneDepth, pixel, 0).r);
    if (dCenter <= 0.0) dCenter = uFar;

    vec2 fogSize = vec2(textureSize(uFog, 0));
    vec2 sceneSize = vec2(textureSize(uSceneDepth, 0));
    vec2 fuv = vUv * fogSize - 0.5;
    ivec2 i0 = ivec2(floor(fuv));
    vec2 f = fract(fuv);

    float sigma = 0.035 * min(dCenter, 55.0) + 0.06;   // metres, grows with distance
    vec4 acc = vec4(0.0);
    float wsum = 0.0;
    for (int j = 0; j < 2; ++j) {
        for (int i = 0; i < 2; ++i) {
            ivec2 tap = clamp(i0 + ivec2(i, j), ivec2(0), ivec2(fogSize) - 1);
            float bw = (i == 0 ? 1.0 - f.x : f.x) * (j == 0 ? 1.0 - f.y : f.y);
            // Full-res coordinate represented by this half-res texel.
            ivec2 fullCoord = ivec2((vec2(tap) + 0.5) / fogSize * sceneSize);
            float dTap = linearize(texelFetch(uSceneDepth, clamp(fullCoord, ivec2(0), ivec2(sceneSize) - 1), 0).r);
            float diff = (dTap - dCenter) / sigma;
            float w = bw * exp(-diff * diff);
            acc += texelFetch(uFog, tap, 0) * w;
            wsum += w;
        }
    }

    vec4 fog;
    if (wsum > 1e-3) {
        fog = acc / wsum;
    } else {
        fog = texelFetch(uFog, clamp(ivec2(round(fuv)), ivec2(0), ivec2(fogSize) - 1), 0);
    }

    // The opaque pass owns surface-to-camera extinction (surface.frag multiplies Lo by
    // exp(-sigmaT*d)), so the composite is ADDITIVE: dst = sceneHdr + scatter.
    vec3 T = vec3(1.0);
    if (uApplyTransmittance != 0) {
        T = exp(-uSigmaT * min(dCenter, uMaxDist));
    }
    fragColor = vec4(scene * T + fog.rgb, 1.0);
}
