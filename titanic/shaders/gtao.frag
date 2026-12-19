#version 460 core
// =============================================================================
// gtao.frag - half-resolution ambient occlusion from the scene depth buffer.
//
// Ground-truth-ish AO (Jimenez et al. 2016 style horizon search) without a G-buffer:
// world-space normals are reconstructed from the derivatives of the reconstructed world
// position, then 8 rotated slices each march AO_STEPS depth samples and track the maximum
// horizon elevation. The per-pixel slice rotation is blue-noise-ish (IGN) and advances
// per frame by the golden ratio, so the residual error is high frequency and the
// downstream temporal filter integrates it.
//
// Output: r = visibility (1 = unoccluded), applied at full resolution by gtao_apply.frag.
// =============================================================================
in vec2 vUv;
layout(location = 0) out vec4 oAo;

uniform sampler2D uDepth;        // full-resolution scene depth, [0,1] (matches uInvViewProj)
uniform mat4 uInvViewProj;       // jittered, same matrix the opaque pass used
uniform vec3 uCameraPos;
uniform vec3 uCameraForward;
uniform vec3 uCameraRight;
uniform float uProjScale;        // (height/2) / tan(fovY/2): pixels per metre at 1 m
uniform vec2 uFullRes;           // full-resolution pixel size
uniform float uRadius;           // world-space search radius (m)
uniform float uIntensity;        // occlusion gain
uniform float uMaxScreenRadius;  // clamp, pixels
uniform int uFrameIndex;

#ifdef WL_BALANCED
#define AO_DIRECTIONS 6
#define AO_STEPS 5
#else
#define AO_DIRECTIONS 8
#define AO_STEPS 6
#endif

float ign(vec2 p) {
    return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715))));
}

// White-noise hash: IGN alone is spatially smooth and leaves visible sweep patterns in
// the AO; a decorrelated hash + the golden-ratio frame offset is what the temporal
// filter wants.
float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

vec3 worldAt(vec2 uv, float depth) {
    vec4 w = uInvViewProj * vec4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    return w.xyz / w.w;
}

// Bilinear reconstruction of the centre position. The scene depth is a NEAREST texture
// (the fog and snow passes need exact depth), so sampling it raw at half-res uv makes the
// reconstructed position staircase by half a full-res texel: on surfaces that recede with
// depth that becomes visible banding in the reconstructed normal. Average the four
// surrounding world positions instead.
vec3 worldAtSmooth(vec2 uv) {
    vec2 texel = 1.0 / uFullRes;
    vec2 uvTex = uv * uFullRes - 0.5;
    vec2 base = floor(uvTex);
    vec2 f = uvTex - base;
    vec3 sum = vec3(0.0);
    for (int y = 0; y <= 1; ++y) {
        for (int x = 0; x <= 1; ++x) {
            vec2 p = clamp(base + vec2(float(x), float(y)), vec2(0.0), uFullRes - 1.0);
            ivec2 ip = ivec2(p);
            float d = texelFetch(uDepth, ip, 0).r;
            float wgt = (x == 0 ? 1.0 - f.x : f.x) * (y == 0 ? 1.0 - f.y : f.y);
            sum += worldAt((p + 0.5) * texel, d) * wgt;
        }
    }
    return sum;
}

void main() {
    const vec2 clampUv = clamp(vUv, vec2(0.0), vec2(1.0));
    float depth = texture(uDepth, clampUv).r;
    if (depth >= 0.9999) {
        oAo = vec4(1.0);
        return;
    }
    vec3 P = worldAtSmooth(clampUv);
    vec3 toCamera = uCameraPos - P;
    float viewDepth = max(dot(-toCamera, uCameraForward), 0.05);

    // Normal from the reconstructed position; fall back to the view vector if the
    // derivatives are degenerate (single-pixel silhouettes).
    vec3 dx = dFdx(P);
    vec3 dy = dFdy(P);
    vec3 N = cross(dx, dy);
    float nLen = length(N);
    N = nLen > 1e-8 ? N / nLen : normalize(toCamera);
    if (dot(N, toCamera) < 0.0) N = -N;

    vec3 V = normalize(toCamera);
    vec3 T = normalize(cross(N, V) + vec3(1e-4, 0.0, 0.0));
    vec3 B = cross(N, T);
    vec2 pixel = 1.0 / uFullRes;

    float radiusPixels = clamp(uRadius * uProjScale / viewDepth, 3.0, uMaxScreenRadius);
    float rotation = fract(hash12(gl_FragCoord.xy) + 0.61803398875 * float(uFrameIndex % 64));

    float occlusion = 0.0;
    for (int d = 0; d < AO_DIRECTIONS; ++d) {
        float ang = (float(d) + rotation) * (6.28318530718 / float(AO_DIRECTIONS));
        vec2 dir = vec2(cos(ang), sin(ang));
        // World direction of this screen-space slice (camera right/up basis).
        vec3 worldDir = uCameraRight * dir.x + normalize(cross(uCameraRight, uCameraForward)) * dir.y;
        float side = dot(worldDir, T) >= 0.0 ? 1.0 : -1.0;
        float horizon = 0.0;
        for (int k = 1; k <= AO_STEPS; ++k) {
            float t = float(k) / float(AO_STEPS);
            // Quadratic spacing: dense near the centre, sparse at the radius.
            vec2 uvS = clampUv + dir * (radiusPixels * t * t) * pixel;
            float dS = texture(uDepth, uvS).r;
            if (dS >= 0.9999) continue;
            vec3 S = worldAt(uvS, dS);
            vec3 v = S - P;
            float len = length(v);
            if (len < 0.02 || len > uRadius * 2.0) continue;
            vec3 vn = v / len;
            float along = dot(vn, T) * side;
            if (along <= 0.05) continue;               // sample must lie in this slice
            float elevation = dot(vn, N) - 0.03;   // bias: ignore sub-2 degree noise
            // Depth falloff: occluders further than the radius count less.
            float falloff = clamp(1.0 - len / (uRadius * 1.5), 0.0, 1.0);
            horizon = max(horizon, elevation * falloff);
        }
        // A horizon below the tangent plane contributes nothing (flat surfaces stay white).
        occlusion += clamp(horizon, 0.0, 1.0);
    }

    float ao = clamp(1.0 - uIntensity * occlusion / float(AO_DIRECTIONS), 0.0, 1.0);
    oAo = vec4(pow(ao, 1.6), 0.0, 0.0, 1.0);
}
