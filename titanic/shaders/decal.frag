#version 460 core
// Deferred decal fragment: reconstruct the visible surface from the scene depth buffer,
// project it into the decal box, and output an albedo ratio. The pass blends with
// glBlendFunc(GL_DST_COLOR, GL_ZERO), i.e.   dst.rgb *= ratio,  so the decal inherits the
// lighting that is already in the HDR scene target (dark stays dark, lamp light stays warm).
#include "noise.glsl"

in vec3 vWorldPos;
flat in int vDecalIndex;
layout(location = 0) out vec4 oColor;

uniform sampler2D uSceneDepth;   // scene depth, GL_DEPTH_COMPONENT (window space, 0..1)
uniform mat4 uInvViewProj;       // inverse of the jittered camera view-projection
uniform vec2 uViewport;          // rendering viewport in pixels

struct GpuDecal {
    mat4 model;
    mat4 invModel;
    vec4 tintType;    // rgb = albedo ratio, w = type
    vec4 params;      // xy = half size (m), z = depth (m), w = opacity
    vec4 extra;       // x = seed
};
layout(std430, binding = 0) readonly buffer DecalBuffer { GpuDecal uDecals[]; };

#define TYPE_RUST 0
#define TYPE_SEDIMENT 1
#define TYPE_DRAG 2
#define TYPE_FOOTPRINT 3
#define TYPE_GENERIC 4

// ---------------------------------------------------------------------------
// patterns, all in metric decal-plane coordinates (p = local.xy * halfSize)
// ---------------------------------------------------------------------------
// Vertical rust run-off: local +Y points downhill (the CPU orients the box that way).
float rustPattern(vec2 lp, vec2 p, float seed) {
    float v = clamp(lp.y * 0.5 + 0.5, 0.0, 1.0);        // 0 at the top edge, 1 at the bottom
    float col = floor((p.x + 64.0) * 7.0);
    float h = hash11(col * 1.37 + seed * 91.7);
    float len = 0.20 + 0.95 * h;                        // each drip runs a different distance
    float run = clamp(v / max(len, 0.05), 0.0, 1.0);
    float drip = (1.0 - run) * smoothstep(0.30, 0.72, h);
    float wobble = vnoise2(vec2(p.x * 34.0, p.y * 2.6 + seed * 7.0));
    drip *= smoothstep(0.12, 0.62, wobble);
    // the wet stain around/past the drips
    float stain = smoothstep(0.30, 0.95, fbm2(p * 1.9 + seed * 13.0, 3));
    return clamp(0.85 * drip + 0.45 * stain, 0.0, 1.0);
}

// Soft silt mound: brighter, lumpy, with a few shell/pebble specks.
float sedimentPattern(vec2 lp, vec2 p, float seed) {
    float r = length(lp + 0.16 * vec2(vnoise2(p * 1.7 + seed) - 0.5, vnoise2(p * 1.9 - seed) - 0.5));
    float mound = 1.0 - smoothstep(0.22, 0.98, r);
    float lumps = vnoise2(p * 7.5 + seed * 3.1);
    float grain = vnoise2(p * 46.0 + seed * 7.0);
    float speck = smoothstep(0.80, 0.97, vnoise2(p * 62.0 - seed * 3.0));
    return clamp(mound * (0.65 + 0.35 * lumps) * (0.90 + 0.10 * grain) + 0.35 * speck * mound, 0.0, 1.0);
}

// Drag / scour groove: a sinuous furrow along local +Y that fades out at both ends.
float dragPattern(vec2 lp, vec2 p, float seed) {
    float endFade = smoothstep(0.0, 0.22, 1.0 - abs(lp.y));
    float wobble = (vnoise2(vec2(lp.y * 2.7 + seed, 1.7)) - 0.5) * 0.45;
    float d = abs(lp.x - wobble);
    float groove = 1.0 - smoothstep(0.16, 0.55, d);
    float breakup = 0.55 + 0.45 * vnoise2(vec2(lp.y * 9.0 + seed * 4.0, lp.x * 7.0));
    return clamp(groove * endFade * breakup, 0.0, 1.0);
}

// Boot print: local +Y is the walking direction, sole + tread bars + a slight twist.
float footprintPattern(vec2 lp, vec2 p, float seed) {
    float twist = (hash11(seed * 3.7 + 1.3) - 0.5) * 0.22;
    float c = cos(twist), s = sin(twist);
    vec2 q = mat2(c, -s, s, c) * lp;
    float fore = 1.0 - smoothstep(0.0, 1.0, length((q - vec2(0.0, 0.34)) / vec2(0.56, 0.64)));
    float heel = 1.0 - smoothstep(0.0, 1.0, length((q - vec2(0.0, -0.56)) / vec2(0.46, 0.30)));
    float sole = max(fore, heel);
    float tread = smoothstep(0.30, 0.70, fract((q.y + 1.0) * 11.0));
    float rounded = 1.0 - smoothstep(0.82, 1.0, length(lp * vec2(1.0, 0.85)));
    return clamp(sole * mix(1.0, 0.55 + 0.45 * tread, smoothstep(0.0, 0.35, sole)) * rounded, 0.0, 1.0);
}

// Generic soft blotch (water-jet disturbance, stains).
float genericPattern(vec2 lp, vec2 p, float seed) {
    float r = length(lp) + 0.30 * (vnoise2(p * 2.4 + seed * 5.0) - 0.5);
    float m = 1.0 - smoothstep(0.15, 1.0, r);
    return clamp(m * (0.45 + 0.55 * fbm2(p * 3.5 + seed * 7.0, 3)), 0.0, 1.0);
}

void main() {
    // Reconstruct the world-space point that is actually visible through this pixel.
    vec2 uv = gl_FragCoord.xy / uViewport;
    float depth = texture(uSceneDepth, uv).r;
    if (depth <= 0.0 || depth >= 0.999999) discard;      // open water / nothing there
    vec4 clip = vec4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    vec4 worldH = uInvViewProj * clip;
    vec3 world = worldH.xyz / worldH.w;

    // Is the visible surface inside this decal's box?
    GpuDecal d = uDecals[vDecalIndex];
    vec4 local4 = d.invModel * vec4(world, 1.0);
    vec3 lp = local4.xyz;
    if (any(greaterThan(abs(lp), vec3(1.0)))) discard;

    const vec2 halfSize = d.params.xy;
    const float seed = d.extra.x;
    const int type = int(d.tintType.w + 0.5);
    const vec2 p = lp.xy * halfSize;                    // metric decal-plane coordinates

    float coverage = 0.0;
    if (type == TYPE_RUST) coverage = rustPattern(lp.xy, p, seed);
    else if (type == TYPE_SEDIMENT) coverage = sedimentPattern(lp.xy, p, seed);
    else if (type == TYPE_DRAG) coverage = dragPattern(lp.xy, p, seed);
    else if (type == TYPE_FOOTPRINT) coverage = footprintPattern(lp.xy, p, seed);
    else coverage = genericPattern(lp.xy, p, seed);

    // Soft box border so the pattern never touches the proxy silhouette.
    vec3 e = 1.0 - abs(lp);
    float border = smoothstep(0.0, 0.10, e.x) * smoothstep(0.0, 0.10, e.y) *
                   smoothstep(0.0, 0.10, e.z);
    coverage = clamp(coverage * border * d.params.w, 0.0, 1.0);

    // Blend state multiplies the destination by this factor:
    //   ratio < 1 -> darker (grooves, compressed mud, stains); ratio > 1 -> brighter (silt).
    oColor = vec4(mix(vec3(1.0), d.tintType.rgb, coverage), 1.0);
}
