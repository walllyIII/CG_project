#version 460 core
// =============================================================================
// snow.vert - marine snow: tens of thousands of real, millimetre-sized flakes in a
// camera-centred wrapping volume. Each flake is lit by the lamp rig exactly like
// the volumetrics (cone, 1/r^2, shadow map, spectral water transmittance, phase
// function), then drawn as an energy-conserving sprite:
//   * its true projected size decides how much light it returns,
//   * lens defocus (circle of confusion) and motion during the shutter spread that
//     same energy over a larger footprint (bokeh discs right in front of the dome,
//     streaks when the vehicle flies fast).
// =============================================================================
#include "common.glsl"

layout(location = 0) in vec4 aSeed;     // xyz position in the unit cube, w random
layout(location = 1) in vec4 aParams;   // x radius (m), y reflectance, z phase, w unused

uniform mat4 uViewProj;         // unjittered
uniform mat4 uPrevViewProj;     // previous frame, unjittered
uniform vec3 uCameraPos;
uniform float uTime;
uniform float uDt;
uniform float uBoxSize;
uniform vec3 uCurrent;          // bottom current (m/s)
uniform vec2 uViewport;         // pixels
uniform float uPixelsPerRadian;
uniform float uFocusDistance;
uniform float uCocScale;        // blur radius (px) per dioptre of defocus
uniform float uShutter;         // fraction of the frame time the shutter is open
uniform vec3 uWhiteBalance;
uniform float uGain;

out vec3 vColor;
out vec2 vLocal;          // sprite coordinates in radii: x along the streak, y across
out float vHalfLength;    // extra half length of the streak, in radii
out float vSoft;          // 0 = sharp speck, 1 = defocused disc

void main() {
    vec3 p = aSeed.xyz * uBoxSize + uCurrent * uTime;
    p += 0.04 * sin(uTime * (0.17 + 0.2 * aSeed.w) + aParams.z * vec3(1.0, 1.7, 2.3));
    vec3 rel = mod(p - uCameraPos + 0.5 * uBoxSize, uBoxSize) - 0.5 * uBoxSize;
    vec3 world = uCameraPos + rel;
    float dist = max(length(rel), 1e-3);
    vec3 rd = rel / dist;

    vec4 clip = uViewProj * vec4(world, 1.0);
    vec4 prevClip = uPrevViewProj * vec4(world - uCurrent * uDt, 1.0);

    float fade = smoothstep(0.10, 0.30, dist) * (1.0 - smoothstep(0.36 * uBoxSize, 0.49 * uBoxSize, dist));
    if (clip.w <= 0.02 || fade <= 0.0) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        vColor = vec3(0.0);
        vLocal = vec2(0.0);
        vHalfLength = 0.0;
        vSoft = 0.0;
        return;
    }

    vec3 radiance = vec3(0.0);
    for (int i = 0; i < MAX_LIGHTS; ++i) {
        if (uLightColor[i].w < 0.5) continue;
        vec3 toLight;
        float lightDist;
        vec3 E = lightIrradiance(i, world, toLight, lightDist);
        if (max(E.r, max(E.g, E.b)) < 1e-7) continue;
        float c = dot(toLight, rd);
        // Millimetre flocs: broad forward lobe plus a strong diffuse-like back lobe.
        float phase = 0.5 * hgPhase(c, 0.5) + 0.5 * hgPhase(c, -0.3);
        radiance += E * waterTransmittance(lightDist + dist) * (shadowSimple(i, world) * phase);
    }

    float radiusPx = aParams.x * uPixelsPerRadian / dist;
    float coc = min(uCocScale * abs(1.0 / dist - 1.0 / uFocusDistance), 0.035 * uViewport.y);
    float spritePx = max(radiusPx, 0.75) + coc;

    vec2 motionPx = vec2(0.0);
    if (prevClip.w > 0.02) {
        motionPx = (clip.xy / clip.w - prevClip.xy / prevClip.w) * 0.5 * uViewport * uShutter;
    }
    float motionLen = length(motionPx);
    vec2 dir = motionLen > 1e-3 ? motionPx / motionLen : vec2(1.0, 0.0);
    float halfLen = 0.5 * min(motionLen, 0.08 * uViewport.y);

    // Energy conservation: the flux of the true disc spread over the drawn capsule.
    float areaTrue = kPi * radiusPx * radiusPx;
    float areaDrawn = kPi * spritePx * spritePx + 4.0 * halfLen * spritePx;
    float energy = areaTrue / areaDrawn;

    vColor = radiance * uWhiteBalance * (aParams.y * uGain * energy * fade);

    vec2 corner = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1)) * 2.0 - 1.0;
    vec2 offsetPx = dir * (corner.x * (halfLen + spritePx)) + vec2(-dir.y, dir.x) * (corner.y * spritePx);
    vLocal = vec2(corner.x * (halfLen / spritePx + 1.0), corner.y);
    vHalfLength = halfLen / spritePx;
    vSoft = clamp(coc / spritePx, 0.0, 1.0);
    gl_Position = clip;
    gl_Position.xy += offsetPx / uViewport * 2.0 * clip.w;
}
