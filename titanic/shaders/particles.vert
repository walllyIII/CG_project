#version 460 core
// =============================================================================
// particles.vert - per-instance billboard generated from gl_VertexID + an SSBO
// read (no vertex buffer). Every particle is lit by the lamp rig exactly like the
// volumetrics: cone + 1/r^2, shadow map, spectral water transmittance and a
// class-dependent phase function. Premultiplied alpha gives a sparse additive
// look for snow/bubbles and a genuinely occluding cloud for dense silt.
// =============================================================================
#include "common.glsl"

struct Particle {
    vec4 posLife;
    vec4 velSize;
    vec4 misc;
};
layout(std430, binding = 0) readonly buffer ParticleBuffer { Particle particles[]; };

uniform mat4 uViewProj;
uniform vec3 uCameraPos;
uniform vec3 uWhiteBalance;
uniform vec2 uViewport;
uniform float uTime;
uniform float uPixelsPerRadian;
uniform float uFocusDistance;
uniform float uCocScale;
uniform float uShutter;
uniform float uGain;

out vec3 vColor;
out vec2 vLocal;
out float vSoft;
out float vAlpha;

void main() {
    Particle pt = particles[gl_InstanceID];
    float life = pt.posLife.w;
    vec3 pos = pt.posLife.xyz;
    float type = pt.misc.x;
    float seed = pt.misc.y;
    float alphaScale = pt.misc.z;
    float lifeMax = pt.misc.w;
    vec3 vel = pt.velSize.xyz;
    float size = pt.velSize.w;

    vColor = vec3(0.0);
    vLocal = vec2(0.0);
    vSoft = 0.0;
    vAlpha = 0.0;

    vec4 clip = uViewProj * vec4(pos, 1.0);
    if (life <= 0.0 || clip.w <= 0.02 || size <= 1.0e-5) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        return;
    }

    vec3 rel = pos - uCameraPos;
    float dist = max(length(rel), 1.0e-3);
    vec3 rd = rel / dist;
    float age = lifeMax > 1.0e5 ? 0.0 : clamp(1.0 - life / max(lifeMax, 1.0e-3), 0.0, 1.0);

    // --- lamp rig scattering ---------------------------------------------------
    vec3 radiance = vec3(0.0);
    for (int i = 0; i < MAX_LIGHTS; ++i) {
        if (uLightColor[i].w < 0.5) continue;
        vec3 toLight;
        float lightDist;
        vec3 E = lightIrradiance(i, pos, toLight, lightDist);
        if (max(E.r, max(E.g, E.b)) < 1.0e-7) continue;
        float c = dot(toLight, rd);
        float phase;
        if (type < 0.5)      phase = 0.5 * hgPhase(c, 0.5) + 0.5 * hgPhase(c, -0.3);
        else if (type < 1.5) phase = waterPhase(c) * 1.35;                  // broad sediment scattering
        else if (type < 2.5) phase = 2.6 * hgPhase(c, 0.85);                // bubble forward glint
        else                 phase = waterPhase(c);
        radiance += E * waterTransmittance(lightDist + dist) * shadowSimple(i, pos) * phase;
    }

    // --- class tint / opacity --------------------------------------------------
    vec3 tint;
    float density;
    if (type < 0.5)      { tint = vec3(0.86, 0.90, 0.94); density = 0.10 * (1.0 - age); }
    else if (type < 1.5) { tint = vec3(0.46, 0.41, 0.33); density = 0.90 * alphaScale; }
    else if (type < 2.5) { tint = vec3(0.78, 0.92, 1.00); density = 0.38 * alphaScale; }
    else                 { tint = vec3(0.46, 0.41, 0.34); density = 0.62 * alphaScale; }

    // sprite size in pixels (true projection + defocus)
    float px = size * uPixelsPerRadian / dist;
    float coc = min(uCocScale * abs(1.0 / dist - 1.0 / uFocusDistance), 0.03 * uViewport.y);
    float spritePx = max(px, 1.0) + coc;
    float fade = smoothstep(0.22, 0.9, dist) * (1.0 - smoothstep(26.0, 48.0, dist));
    float energy = (px * px) / (spritePx * spritePx);
    float a = clamp(density * fade * energy, 0.0, 0.92);

    vColor = radiance * tint * uWhiteBalance * uGain * a;
    vAlpha = a;
    vSoft = clamp(coc / spritePx + 0.05, 0.0, 1.0);

    vec2 corner = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1)) * 2.0 - 1.0;
    vLocal = corner;
    gl_Position = clip;
    gl_Position.xy += corner * spritePx / uViewport * 2.0 * clip.w;
}