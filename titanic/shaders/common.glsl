// =============================================================================
// common.glsl - shared by the surface / fog / snow shaders (included, never
// compiled on its own):
//   * the helmet lamps and the Argus key and fill lights
//   * shadow lookups in an array of perspective depth maps
//   * the spectral water transmittance table
//   * the particle phase function
// =============================================================================
#ifndef COMMON_GLSL
#define COMMON_GLSL

#define MAX_LIGHTS 6
#define SHADOW_SIZE 2048.0
#define WATER_LUT_MAX 160.0
#define WATER_LUT_SIZE 256.0

const float kPi = 3.14159265358979;

uniform vec4 uLightPosRadius[MAX_LIGHTS];   // xyz world position, w emitter radius (m)
uniform vec4 uLightDirTan[MAX_LIGHTS];      // xyz beam axis, w tan(half fov) of the shadow frustum
uniform vec4 uLightRight[MAX_LIGHTS];       // xyz shadow-frustum right axis
uniform vec4 uLightUp[MAX_LIGHTS];          // xyz shadow-frustum up axis
uniform vec4 uLightColor[MAX_LIGHTS];       // rgb on-axis radiant intensity, w enabled
uniform vec4 uLightCone[MAX_LIGHTS];        // x cosInner, y cosOuter, z near, w far
uniform mat4 uLightViewProj[MAX_LIGHTS];
uniform int uShadowsOn;
uniform float uLightShadow[MAX_LIGHTS];     // one-based layer, 0 for a fill lamp
uniform sampler2DArrayShadow uShadowCmp;    // hardware 2x2 PCF compare
uniform sampler2DArray uShadowTex;          // raw depth for the blocker search
uniform sampler2D uWaterLut;                // T_rgb(total path), u = sqrt(d / WATER_LUT_MAX)

// --- water -------------------------------------------------------------------
// Fraction of lamp light (per camera channel) that survives `d` metres of sea water.
vec3 waterTransmittance(float d) {
    float u = sqrt(clamp(d / WATER_LUT_MAX, 0.0, 1.0));
    return texture(uWaterLut, vec2((u * (WATER_LUT_SIZE - 1.0) + 0.5) / WATER_LUT_SIZE, 0.5)).rgb;
}

// Henyey-Greenstein lobe, normalised over the sphere.
float hgPhase(float cosTheta, float g) {
    float g2 = g * g;
    float inv = inversesqrt(max(1.0 + g2 - 2.0 * g * cosTheta, 1e-4));
    return ((1.0 - g2) / (4.0 * kPi)) * inv * inv * inv;
}

// Residual (delta-Eddington scaled) phase function of oceanic particles: a broad
// forward lobe plus a weak backscatter lobe.
// cosTheta = dot(direction the light travels, direction the scattered light travels).
float waterPhase(float cosTheta) {
    return 0.92 * hgPhase(cosTheta, 0.70) + 0.08 * hgPhase(cosTheta, -0.40);
}

// --- lamps -------------------------------------------------------------------
// Beam profile: 1 inside the inner cone, smooth roll-off to 0 at the outer cone.
float lightCone(int i, float cosAxis) {
    float t = clamp((cosAxis - uLightCone[i].y) / max(uLightCone[i].x - uLightCone[i].y, 1e-4), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

// Unshadowed, unattenuated irradiance of light i at world point P (I * cone / r^2).
// Also returns the unit vector P -> light and the distance.
vec3 lightIrradiance(int i, vec3 P, out vec3 toLight, out float dist) {
    vec3 d = uLightPosRadius[i].xyz - P;
    float r2 = max(dot(d, d), 1e-4);
    dist = sqrt(r2);
    toLight = d / dist;
    float cone = lightCone(i, dot(-toLight, uLightDirTan[i].xyz));
    return uLightColor[i].rgb * (uLightColor[i].w * cone / max(r2, 0.04));
}

// --- shadows -----------------------------------------------------------------
vec2 vogelDisk(int k, int n, float rotation) {
    float r = sqrt((float(k) + 0.5) / float(n));
    float a = float(k) * 2.39996323 + rotation;
    return r * vec2(cos(a), sin(a));
}

// Map light-axis metres to the OpenGL depth range. Keep all bias and
// penumbra calculations in metres, including the PCSS blocker search.
float shadowDepth(float z, float nearZ, float farZ) {
    return clamp((farZ / (farZ - nearZ)) * (1.0 - nearZ / max(z, nearZ)), 0.0, 1.0);
}

// One hardware-PCF tap; used by the volumetrics and the particles.
float shadowSimple(int i, vec3 P) {
    if (uShadowsOn == 0 || uLightShadow[i] < 0.5) return 1.0;
    vec4 c = uLightViewProj[i] * vec4(P, 1.0);
    if (c.w <= uLightCone[i].z) return 1.0;
    vec2 uv = c.xy / c.w * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) return 1.0;
    float ref = shadowDepth(c.w - 0.06, uLightCone[i].z, uLightCone[i].w);
    return texture(uShadowCmp, vec4(uv, uLightShadow[i]-1., ref));
}

// Percentage-closer soft shadows: blocker search -> penumbra estimate -> PCF.
// The comparison depth follows the receiver plane, so wide kernels do not
// self-shadow sloped plating and only a tiny constant bias is needed.
#ifdef WL_BALANCED
#define PCSS_BLOCKER_TAPS 4
#define PCSS_FILTER_TAPS 5
#else
#define PCSS_BLOCKER_TAPS 6
#define PCSS_FILTER_TAPS 8
#endif
float shadowPCSS(int i, vec3 P, vec3 N, float rotation) {
    if (uShadowsOn == 0 || uLightShadow[i] < 0.5) return 1.0;
    vec3 lightPos = uLightPosRadius[i].xyz;
    float sourceRadius = uLightPosRadius[i].w;
    vec3 axis = uLightDirTan[i].xyz;
    float tanHalf = uLightDirTan[i].w;
    float nearZ = uLightCone[i].z;
    float farZ = uLightCone[i].w;

    float z0 = dot(P - lightPos, axis);
    if (z0 <= uLightCone[i].z) return 1.0;
    float texel = 2.0 * z0 * tanHalf / SHADOW_SIZE;          // world size of one shadow texel here
    vec3 toLight = normalize(lightPos - P);
    float NdotL = max(dot(N, toLight), 0.0);
    vec3 Po = P + N * (texel * (1.0 + 2.0 * (1.0 - NdotL)) + 0.004);   // normal offset

    vec4 c = uLightViewProj[i] * vec4(Po, 1.0);
    float z = c.w;
    vec2 uv = c.xy / c.w * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.002))) || any(greaterThan(uv, vec2(0.998)))) return 1.0;

    float uvPerMetre = 1.0 / (2.0 * z * tanHalf);
    // Receiver plane: metres of depth per unit of shadow uv.
    vec2 grad = vec2(0.0);
    float nf = dot(N, axis);
    if (nf < -0.04) {
        grad = -vec2(dot(N, uLightRight[i].xyz), dot(N, uLightUp[i].xyz)) / (nf * uvPerMetre);
        float limit = 5.0 / uvPerMetre;
        grad = clamp(grad, vec2(-limit), vec2(limit));
    }
    float bias = 0.008 + 1.25 * texel;

    // 1) blocker search
    float searchUv = (2.0 * sourceRadius + 2.0 * texel) * uvPerMetre;
    float blockerSum = 0.0;
    float blockerCount = 0.0;
    for (int k = 0; k < PCSS_BLOCKER_TAPS; ++k) {
        vec2 o = vogelDisk(k, PCSS_BLOCKER_TAPS, rotation) * searchUv;
        float depth = texture(uShadowTex, vec3(uv + o, uLightShadow[i]-1.)).r;
        float d = (nearZ * farZ) / (nearZ + (1.0 - depth) * (farZ - nearZ));
        if (d < z + dot(grad, o) - bias) {
            blockerSum += d;
            blockerCount += 1.0;
        }
    }
    if (blockerCount < 0.5) return 1.0;
    float zBlocker = blockerSum / blockerCount;

    // 2) penumbra width at the receiver (similar triangles), in metres
    float penumbra = 2.0 * sourceRadius * (z - zBlocker) / max(zBlocker, 0.05);
    float filterUv = clamp(penumbra, 1.5 * texel, 1.2) * uvPerMetre;

    // 3) filter
    float lit = 0.0;
    for (int k = 0; k < PCSS_FILTER_TAPS; ++k) {
        vec2 o = vogelDisk(k, PCSS_FILTER_TAPS, rotation + 1.7) * filterUv;
        float ref = shadowDepth(z + dot(grad, o) - bias, nearZ, farZ);
        lit += texture(uShadowCmp, vec4(uv + o, uLightShadow[i]-1., ref));
    }
    return lit / float(PCSS_FILTER_TAPS);
}

// --- small utilities -----------------------------------------------------------
// Interleaved gradient noise (Jimenez 2014): well distributed over 3x3 neighbourhoods,
// which is exactly what the temporal filter integrates.
float interleavedGradientNoise(vec2 pixel) {
    return fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715))));
}

float luminance(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

#endif
