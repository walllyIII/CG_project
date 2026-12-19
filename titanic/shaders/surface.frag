#version 460 core
// =============================================================================
// surface.frag - every opaque surface of the wreck site.
//
// Lighting is purely local (nothing reaches 3,800 m from the sun): two ROV lamps
// and the Argus flood, each with PCSS soft shadows. Light is attenuated along the
// whole optical path lamp -> surface -> lens with the spectral water table, which
// is what makes near steel warm and distant steel teal.
//
// Materials are procedural and keyed by a per-vertex `kind`:
//   0 corroded steel   1 hull shell (strakes, butts, rivets, portholes, run-off)
//   2 sediment         3 rusticle   4 deck   5 rock / debris   6 void
//   8 emissive (lamp lenses)   9 chunked seabed (sediment + deformation)
// =============================================================================
#include "common.glsl"
#define MATERIAL_LATTICE
#include "noise.glsl"
#include "probe_gi.glsl"

in vec3 vWorldPos;
in vec3 vRestPos;
uniform mat4 uModel;
uniform int uMovingCase;
uniform float uResidue;
in vec3 vNormal;
in vec2 vUv;
in float vWear;
flat in float vKind;

layout(location = 0) out vec4 oColor;
// W6 MRT G-buffer for SSR: world normal (rgb) + roughness (a). Written on every opaque pass.
layout(location = 1) out vec4 oGBuffer;

uniform vec3 uCameraPos;
uniform vec3 uCameraForward;
uniform vec3 uCameraRight;
uniform float uPixelAngle;      // radians subtended by one pixel
uniform int uFrameIndex;
uniform int uDebugView;
uniform float uFill;            // multiply-scattered fill, fraction of the direct irradiance

uniform sampler2D uAlbedoTex;   // rgb = 0.5 * modulation, a = roughness detail
uniform sampler2D uNormalTex;
uniform float uTiling;          // 1 / (tile size in metres)
uniform int uRoomId;          // static room draw only, 0 outside
uniform float uInteriorFill;    // 1 when the camera is inside a room: interior ambient fill

// Sediment deformation heightfield (must match surface.vert / scene/deformation.hpp).
uniform sampler2D uDeformTex;
uniform vec4 uDeformRect;       // xy = world-space min (x,z), zw = world size
uniform int uDeformOn;

uniform int uLaserOn;
uniform float uLaserExtinction;

#define KIND_STEEL 0
#define KIND_HULL 1
#define KIND_SEDIMENT 2
#define KIND_RUSTICLE 3
#define KIND_DECK 4
#define KIND_ROCK 5
#define KIND_VOID 6
#define KIND_BIO 7
#define KIND_EMISSIVE 8
#define KIND_SEABED 9
#define KIND_SUIT 10
#define KIND_SUIT_AMBER 11
#define KIND_SHACKLE 12
#define KIND_DRIFT 13
#define KIND_TIMBER 14
#define KIND_ANCHOR 15
#define KIND_RAIL 16
#define KIND_BRONZE 17
#define KIND_FURNACE 18
#define KIND_BRASS 19
#define KIND_ENAMEL 20
#define KIND_GARNET 21
#define KIND_LINEN 22
#define KIND_MIRROR 23
#define KIND_SUB_HULL 24
#define KIND_SUB_FRAME 25
#define KIND_SUB_TRIM 26
#define KIND_SUB_LENS 27
#define KIND_PROMENADE 28
#define KIND_SCALE 29
#define KIND_KEY_METAL 30
#define KIND_LINING 31

// Must match scene/hull.hpp (hull::shape).
const float kHullZ0 = -6.0;
const float kStrake = 1.83;
const float kPlate = 9.14;
const float kPortPitch = 2.44;
const float kPortRadius = 0.23;

// Linear-light albedos. Everything on the wreck is dark: black mill scale and old
// paint, brown and red-brown oxides. Only the living rusticle growth is bright.
const vec3 kScale = vec3(0.021, 0.018, 0.016);
const vec3 kPaint = vec3(0.012, 0.012, 0.013);     // surviving hull black above the waterline
const vec3 kRustBrown = vec3(0.058, 0.031, 0.019);
const vec3 kRustRed = vec3(0.135, 0.053, 0.024);
const vec3 kRustOrange = vec3(0.285, 0.112, 0.034);
const vec3 kRustOchre = vec3(0.410, 0.245, 0.085);
const vec3 kSilt = vec3(0.245, 0.222, 0.184);
const vec3 kBio = vec3(0.520, 0.470, 0.400);       // brittle stars, anemones: pale, almost colourless

struct Detail {
    vec3 tint;      // albedo modulation around 1
    float rough;    // 0..1, 0.5 = neutral
    vec3 normal;    // world-space detail normal
};

// World-space triplanar lookup of the tiling detail maps (no UV seams, no stretching
// on the stem or on tubes). Normals use the "whiteout" blend.
Detail triplanarDetail(vec3 P, vec3 N, float tiling, float strength, vec3 dx, vec3 dy) {
    vec3 w = abs(N);
    w *= w;
    w *= w;
    w /= (w.x + w.y + w.z);
    vec3 uv = P * tiling;
    dx *= tiling;
    dy *= tiling;
    vec4 a = vec4(0.0);
    // A nearly axis-aligned plate needs only one projected pair.
    vec3 mixed = vec3(0.0);
    for(int axis=0;axis<3;++axis) {
        if(w[axis]<.00001)continue;
        vec2 q = axis==0 ? uv.zy : (axis==1 ? uv.xz : uv.xy);
        vec2 gx = axis==0 ? dx.zy : (axis==1 ? dx.xz : dx.xy);
        vec2 gy = axis==0 ? dy.zy : (axis==1 ? dy.xz : dy.xy);
        a += textureGrad(uAlbedoTex,q,gx,gy)*w[axis];
        vec3 m=textureGrad(uNormalTex,q,gx,gy).xyz*2.0-1.0;
        vec3 proj=axis==0 ? m.zyx : (axis==1 ? m.xzy : m);
        proj[axis]=0.;
        vec3 normal=N+proj*strength;
        normal[axis]=abs(m.z)*N[axis];
        mixed+=normal*w[axis];
    }
    Detail d;
    d.tint = a.rgb * 2.0;
    d.rough = a.a;
    d.normal = normalize(mixed);
    return d;
}

// 1 below lo, 0 above hi (smoothstep with reversed edges is undefined behaviour in GLSL).
float fadeOut(float lo, float hi, float x) { return 1.0 - smoothstep(lo, hi, x); }

// Bump mapping from a procedural height (metres) using screen-space derivatives
// (Mikkelsen 2010): no tangent frame needed.
vec3 bumpNormal(vec3 P, vec3 N, float height) {
    vec3 dpdx = dFdx(P);
    vec3 dpdy = dFdy(P);
    float dhdx = dFdx(height);
    float dhdy = dFdy(height);
    vec3 r1 = cross(dpdy, N);
    vec3 r2 = cross(N, dpdx);
    float det = dot(dpdx, r1);
    vec3 grad = sign(det) * (dhdx * r1 + dhdy * r2);
    return normalize(abs(det) * N - grad);
}

// A century of iron-eating bacteria: black scale, brown and red-brown oxide in
// low-contrast patches. `wear` (per vertex) pushes toward the active red / orange rust.
vec3 corrodedSteel(vec3 P, float wear) {
    float n1 = fbm3(P * 0.42, 3);              // ~2.5 m tone drift
    float n2 = fbm3(P * 2.6 + 17.0, 3);        // ~40 cm patches
    float n3 = vnoise3(P * 12.0);              // ~8 cm mottling
    float t = 0.30 * n1 + 0.45 * n2 + 0.25 * n3;
    vec3 c = kRustBrown * (0.55 + 0.90 * t);
    c = mix(c, kScale, 0.85 * (1.0 - smoothstep(0.30, 0.43, t)));         // black scale where everything is low
    float red = smoothstep(0.50, 0.80, 0.55 * n2 + 0.45 * n3 + 0.34 * wear - 0.06);
    c = mix(c, kRustRed, 0.70 * red);
    float orange = smoothstep(0.62, 0.90, 0.5 * n3 + 0.5 * n1 + 0.42 * wear - 0.05);
    c = mix(c, kRustOrange, 0.50 * orange);
    return c;
}

// Colour along a rusticle: dark where it is anchored, orange body, pale ochre growing tip.
vec3 rusticleColour(float along, float h) {
    vec3 c = mix(kRustBrown * 1.25, kRustRed, smoothstep(0.0, 0.22, along));
    c = mix(c, kRustOrange, smoothstep(0.12, 0.70, along) * (0.40 + 0.55 * h));
    c = mix(c, kRustOchre, smoothstep(0.55, 1.0, along) * (0.20 + 0.60 * h));
    return c;
}

// Rusticle flows on the plating: tapering strands that start on the line fs = 0 (a lap
// seam) and run down the plate. Returns x = coverage, y = position along the strand
// (0 root .. 1 tip), z = rounded cross-section, w = per-strand random.
vec4 drip(float s, float fs, float cellWidth, float seed, float maxLength, float density, float px) {
    float u = s / cellWidth;
    float c = floor(u);
    float h = hash12(vec2(c, seed));
    float h2 = hash12(vec2(c + 71.0, seed + 13.0));
    float h3 = hash12(vec2(c + 19.0, seed + 47.0));
    float len = maxLength * (0.05 + 0.95 * h * h) * (0.20 + 0.80 * density) * step(h3, 0.15 + 0.85 * density);
    float along = fs / max(len, 1e-3);
    if (len <= 0.0 || along >= 1.0 || fs < 0.0) return vec4(0.0, 1.0, 0.0, h);
    float w = 0.18 + 0.22 * h2;                                  // half width, in cells
    float centre = (c + 0.5 + (h - 0.5) * 2.0 * (0.46 - w)) * cellWidth;
    centre += 0.035 * cellWidth * sin(fs * 7.0 + h2 * 40.0);     // strands are never ruler straight
    float halfWidth = cellWidth * w * (0.22 + 0.78 * sqrt(1.0 - along));
    float x = abs(s - centre) / halfWidth;
    float aa = clamp(px / halfWidth, 0.03, 1.0);
    float cover = (1.0 - smoothstep(1.0 - aa, 1.0 + aa, x)) * (1.0 - smoothstep(0.80, 1.0, along)) *
                  smoothstep(0.0, 0.015, fs);
    return vec4(cover, along, sqrt(max(1.0 - x * x, 0.0)), h2);
}

// Half breadth of the shell at distance s aft of the stem head and height y
// (hull::shape::halfWidthAt, above the waterline).
float hullHalfWidth(float s, float y) {
    float t = s - 2.6 * clamp((12.0 - y) / 30.0, 0.0, 1.0);
    if (t <= 0.0) return 0.0;
    float bw = 14.1 * pow(1.0 - exp(-t / 34.0), 1.6);
    float v = clamp((y - 1.0) / 11.2, 0.0, 1.0);
    return bw + (14.1 * (1.0 - exp(-t / 24.0)) - bw) * v * (0.45 + 0.55 * v);
}

// --- lebensspuren -----------------------------------------------------------
// Half of what makes an abyssal plain read as *abyssal plain* is the traffic: every
// square metre is crossed by the winding plough marks of sea cucumbers and the
// stitched trails of brittle stars. Drawing them as iso-contours of one smooth field
// gives meanders that never repeat and never self-intersect wrongly - and three
// different animals can share the same field at three different iso levels, so the
// whole set costs three noise evaluations instead of nine.
// Returns (field value, |gradient| per unit of p) so a world-space distance to any
// contour is just |w - iso| / (grad * scale).
vec2 trailField(vec2 p, float seed) {
    const float e = 0.06;
    float w = 0.66 * vnoise2(p + seed) + 0.34 * vnoise2(p * 2.17 + seed + 5.3);
    float wx = 0.66 * vnoise2(p + vec2(e, 0.0) + seed) + 0.34 * vnoise2((p + vec2(e, 0.0)) * 2.17 + seed + 5.3);
    float wy = 0.66 * vnoise2(p + vec2(0.0, e) + seed) + 0.34 * vnoise2((p + vec2(0.0, e)) * 2.17 + seed + 5.3);
    return vec2(w, max(length(vec2(wx - w, wy - w)) / e, 1e-4));
}

// Cross-section of one trail: x = trough (sediment pushed aside), y = levee ridges.
vec2 trailProfile(float distance, float halfWidth) {
    float t = distance / max(halfWidth, 1e-4);
    float trough = exp(-t * t * 1.7);
    float levee = exp(-(t - 1.3) * (t - 1.3) * 5.0);
    return vec2(trough, levee);
}

// Distance (m) from a seabed point to the shell where it enters the mud.
float hullFootprintDistance(vec3 P) {
    float s = P.z - kHullZ0;
    float sc = clamp(s, 0.0, 140.0);
    float halfWidth = hullHalfWidth(sc, max(P.y, 1.0));
    return length(vec2(max(abs(P.x) - halfWidth, 0.0), s - sc));
}

#include "survey.glsl"

void main() {
    vec3 P = vWorldPos;
    vec3 Ng = normalize(vNormal);
    if (!gl_FrontFacing) Ng = -Ng;
    vec3 toCamera = uCameraPos - P;
    float viewDist = length(toCamera);
    vec3 V = toCamera / max(viewDist, 1e-4);
    float px = viewDist * uPixelAngle;          // world size of one pixel here (m)
    int kind = int(vKind + 0.5);

    // Keep scratches on the turning lock and door attached to the steel.
    // Only rigid components use this frame. Lighting stays in world space.
    if(uMovingCase!=0) {
        P=vRestPos;
        Ng=transpose(mat3(uModel))*Ng;
    }

    // Two octaves of tiling detail: ~4 m tiles for the mid range, ~0.7 m for close-ups.
    // Work out the gradients before divergent sampling. At nine metres
    // the second octave has zero weight, including its normal map.
    vec3 dpdx=dFdx(P), dpdy=dFdy(P);
    // Survey iron already has a fine flake layer with its own normal
    // and roughness. Avoid a second pair of texture reads per axis.
    bool ironUndercoat = uSurveyReady!=0 && (kind==KIND_STEEL || kind==KIND_SHACKLE ||
        kind==KIND_ANCHOR || kind==KIND_RAIL || kind==KIND_FURNACE || kind==KIND_PROMENADE);
    bool surveyedDeck = uSurveyReady!=0 && (kind==KIND_DECK || kind==KIND_TIMBER);
    Detail coarse = triplanarDetail(P, Ng, uTiling, 0.55, dpdx, dpdy);
    float nearFade = (ironUndercoat || surveyedDeck) ? 0. : fadeOut(2.0, 9.0, viewDist);
    Detail fine = coarse;
    if(nearFade>0.) fine = triplanarDetail(P + 3.7, Ng, uTiling * 5.7, 0.8, dpdx, dpdy);
    vec3 detailTint = coarse.tint * mix(vec3(1.0), fine.tint, 0.65 * nearFade);
    vec3 N = normalize(mix(coarse.normal, normalize(coarse.normal + (fine.normal - Ng) * 0.9), nearFade));
    float detailRough = mix(coarse.rough, fine.rough, 0.5 * nearFade);

    vec3 albedo = vec3(0.1);
    float rough = 0.85;
    float f0 = 0.03;
    float height = 0.0;       // procedural relief (m) -> bump
    float aperture = 0.0;
    float siltBias = 0.0;     // how readily silt settles on this material
    float siltMax = 0.88;
    vec3 emission = vec3(0.0);   // light-source surfaces add their own radiance
    float suitDamping = 1.0;     // < 1 for the first-person rig (see KIND_SUIT)

    if (kind == KIND_HULL) {
        // ---------------- riveted shell plating ----------------
        float s = P.z - kHullZ0;
        // Top edge of the side plating, matching scene/hull.hpp exactly: forecastle sheer
        // forward of kForecastleEndS (34 m), well-deck bulwark top aft of it.
        float hullTop = s < 34.0 ? (11.95 - 0.0140 * s) : (9.904 + 0.0025 * (s - 34.0));
        float drop = hullTop - P.y;                     // metres below the sheer line
        float k = floor(drop / kStrake);
        float fs = drop - k * kStrake;                  // metres below this strake's upper seam
        float dSeam = min(fs, kStrake - fs);
        float stagger = hash11(k * 7.31 + 2.0) * kPlate;
        float u = (s + stagger) / kPlate;
        float plate = floor(u);
        float fb = (u - plate) * kPlate;
        float dButt = min(fb, kPlate - fb);
        float plateHash = hash12(vec2(plate, k));

        albedo = corrodedSteel(P * vec3(1.0, 0.38, 1.0), vWear);            // stretched: everything runs downward
        albedo *= 0.88 + 0.24 * plateHash;                                   // plate-to-plate tone

        // Run-off: rust washes down the plating, strongest right under a seam. Strongly
        // anisotropic noise: centimetres across, metres long.
        float below = exp(-fs / 0.8);
        float streakA = vnoise2(vec2(s * 4.6 + k * 13.7, drop * 0.20));
        float streakB = vnoise2(vec2(s * 15.0 + 5.0, drop * 0.55 + 3.0));
        float streak = smoothstep(0.50, 0.88, 0.58 * streakA + 0.42 * streakB + 0.28 * below + 0.18 * vWear);
        albedo = mix(albedo, mix(kRustRed, kRustOrange, streakB), 0.50 * streak);
        float dark = smoothstep(0.58, 0.90, vnoise2(vec2(s * 7.3 + 31.0, drop * 0.28 + k * 3.0)));
        albedo *= 1.0 - 0.45 * dark * (1.0 - streak);                         // black weeping between them

        // Rusticle flows under every lap seam, in clusters.
        float density = smoothstep(0.28, 0.72, vnoise2(vec2(s * 0.33 + 3.0, k * 5.3 + 1.7)));
        density = max(density, 0.3 * vWear);
        vec4 dA = drip(s, fs, 0.21, k * 3.1 + 0.5, 1.70, density, px);
        vec4 dB = drip(s + 0.05, fs, 0.085, k * 5.7 + 9.5, 0.85, min(1.0, density + 0.2), px);
        vec4 dr = dA.x * dA.z >= dB.x * dB.z ? dA : dB;
        float grain = 0.75 + 0.5 * vnoise2(vec2(s * 90.0, drop * 22.0));
        albedo = mix(albedo, rusticleColour(dr.y, dr.w) * grain, dr.x * (0.55 + 0.45 * dr.z) * (uSurveyReady==0?1.:.36));
        float bumpFade = clamp(0.035 / max(px, 1e-4), 0.0, 1.0);
        height += 0.022 * dr.x * dr.z * (1.0 - 0.75 * dr.y) * bumpFade;

        // Lap seams (in / out strakes) and butt joints.
        float seamWidth = max(0.014, 1.2 * px);
        float seam = 1.0 - smoothstep(0.35 * seamWidth, seamWidth, dSeam);
        float butt = 1.0 - smoothstep(0.35 * seamWidth, seamWidth, dButt);
        float crease = max(seam, 0.7 * butt) * clamp(0.03 / max(px, 1e-4), 0.0, 1.0);
        albedo *= 1.0 - 0.55 * crease * (1.0 - dr.x);
        float lap = 0.010;
        float hThis = mod(k, 2.0) * 0.024;
        float hOther = 0.024 - hThis;
        height += mix(hOther, hThis, smoothstep(-lap, lap, fs) * smoothstep(-lap, lap, kStrake - fs));
        height -= 0.004 * butt;
        // Plating dished between the frames ("hungry horse"), 24 in frame spacing forward.
        height += 0.0035 * cos(6.2831853 * s / 0.61) * fadeOut(6.0, 18.0, viewDist);

        // Rivets: double rows along the seams, rows at the butts, single rows on the frames.
        float rivetFade = fadeOut(2.5, 8.0, viewDist) * clamp(0.012 / max(px, 1e-4), 0.0, 1.0);
        if (rivetFade > 0.0) {
            float pitch = 0.092;
            float ax = (fract(s / pitch) - 0.5) * pitch;
            float ax2 = (fract(s / pitch + 0.5) - 0.5) * pitch;
            float ay = (fract(drop / pitch) - 0.5) * pitch;
            float d = length(vec2(ax, fs - 0.045));
            d = min(d, length(vec2(ax2, fs - 0.105)));
            d = min(d, length(vec2(ax, (kStrake - fs) - 0.045)));
            d = min(d, length(vec2(ay, fb - 0.045)));
            d = min(d, length(vec2(ay, (kPlate - fb) - 0.045)));
            float frameX = (fract(s / 0.61) - 0.5) * 0.61;
            float frameY = (fract(drop / 0.18) - 0.5) * 0.18;
            d = min(d, length(vec2(frameX, frameY)));
            float rr = d / 0.017;
            float dome = max(0.0, 1.0 - rr * rr) * (1.0 - dr.x);
            height += 0.006 * dome * rivetFade;
            albedo = mix(albedo, albedo * 1.25 + 0.004, min(1.0, 2.0 * dome) * rivetFade * 0.5);
        }

        // Portholes: three rows of sidelights. Bronze rim, glass (or a black hole where it
        // is gone), rust tears below each one.
        float row = clamp(floor((drop - 1.40) / 2.70), 0.0, 2.0);
        float rowDrop = 2.75 + 2.70 * row;
        float rowStart = row < 0.5 ? 15.0 : (row < 1.5 ? 9.0 : 21.0);
        float rowEnd = row < 0.5 ? 43.0 : 138.0;
        float cell = floor((s - rowStart) / kPortPitch + 0.5);
        float centreS = rowStart + cell * kPortPitch;
        float portHash = hash12(vec2(cell, row * 19.0 + 3.0));
        float present = step(33.65,centreS) * step(-0.5, cell) * step(centreS, rowEnd) * step(0.20, portHash);
        vec2 q = vec2(s - centreS, drop - rowDrop);
        float dq = length(q);
        float edge = max(0.012, 1.5 * px);
        float glass = present * (1.0 - smoothstep(kPortRadius - edge, kPortRadius, dq));
        float rim = present * smoothstep(kPortRadius - edge, kPortRadius, dq) *
                    (1.0 - smoothstep(kPortRadius + 0.045, kPortRadius + 0.045 + edge, dq));
        float tearNoise = vnoise2(vec2(s * 21.0, drop * 1.3 + cell));
        float tears = present * fadeOut(0.0, kPortRadius * 1.15, abs(q.x)) * step(0.0, q.y) *
                      exp(-q.y / (0.5 + 1.5 * portHash)) * (1.0 - glass) * (0.35 + 0.65 * tearNoise);
        albedo = mix(albedo, mix(kRustRed, kRustOrange, tearNoise), 0.70 * tears);
        albedo = mix(albedo, vec3(0.050, 0.041, 0.026) * (0.7 + 0.6 * portHash), 0.7 * rim);    // tarnished bronze
        float open = step(0.72, portHash);                                                       // glass gone
        albedo = mix(albedo, mix(vec3(0.016, 0.019, 0.017), vec3(0.002), open), glass);
        rough = mix(rough, mix(0.35, 1.0, open), glass);
        f0 = mix(f0, mix(0.006, 0.0, open), glass);
        height += (0.022 * rim - 0.050 * glass) * clamp(0.05 / max(px, 1e-4), 0.0, 1.0);

        albedo *= mix(vec3(1.0), detailTint, 1.0 - glass);
        rough = clamp(rough * (0.85 + 0.3 * detailRough), 0.05, 1.0);
        aperture = glass;
        N = normalize(mix(N, Ng, glass));
    } else if (kind == KIND_SEDIMENT || kind == KIND_SEABED || kind == KIND_DRIFT) {
        // ---------------- abyssal ooze ----------------
        float macro = fbm2(P.xz * 0.05, 3);
        float mid = fbm2(P.xz * 0.7 + 9.0, 3);
        float grainS = vnoise2(P.xz * 23.0);
        float nearS = fadeOut(3.0, 10.0, viewDist);
        float blotch = fbm2(P.xz * 0.23 + 41.0, 3);
        albedo = kSilt * (0.74 + 0.26 * macro + 0.16 * mid + 0.08 * (grainS - 0.5) * nearS) * detailTint;
        if (kind == KIND_SEABED) {
            // Freshly dug sediment is darker and wetter-looking; the depression also
            // catches less of the marine snow that settles on undisturbed mud.
            vec2 duv = (P.xz - uDeformRect.xy) / uDeformRect.zw;
            float dug = texture(uDeformTex, duv).r;
            albedo *= 1.0 - 0.38 * smoothstep(0.015, 0.30, dug);
        }
        // darker, organic-rich patches and paler winnowed ones
        albedo *= 1.0 - 0.22 * smoothstep(0.52, 0.72, blotch) + 0.12 * fadeOut(0.30, 0.50, blotch);

        // Lebensspuren: burrow openings, each with a low mound of excavated mud.
        vec2 g = P.xz / 0.62;
        vec2 cellB = floor(g);
        float hb = hash12(cellB + 4.7);
        float hasBurrow = step(0.55, hash12(cellB + 21.3));
        vec2 jitter = vec2(hash12(cellB + 1.3), hash12(cellB + 8.1));
        float r = length((fract(g) - (0.25 + 0.5 * jitter)) * 0.62);
        float holeR = 0.010 + 0.022 * hb;
        float hole = hasBurrow * (1.0 - smoothstep(0.55 * holeR, holeR + px, r));
        float moundR = 4.0 * holeR + 0.02;
        float mound = hasBurrow * exp(-r * r / (moundR * moundR));
        float burrowFade = fadeOut(7.0, 16.0, viewDist);
        albedo *= 1.0 + 0.10 * mound * burrowFade;
        albedo = mix(albedo, albedo * 0.10, hole * burrowFade);

        // Rust flakes shed by the rusticles stain the mud around the hull.
        float hullDist = hullFootprintDistance(P);
        float stainNoise = fbm2(P.xz * 0.9 + 3.0, 3);
        float stain = exp(-hullDist / 2.6) * smoothstep(0.28, 0.70, stainNoise + 0.35 * exp(-hullDist / 0.9));
        albedo = mix(albedo, vec3(0.170, 0.082, 0.040) * (0.7 + 0.6 * mid), 0.70 * stain);
        float flake = step(0.80, hash12(floor(P.xz * 9.0))) * exp(-hullDist / 4.0) * nearS;
        albedo = mix(albedo, kRustRed, 0.6 * flake);
        albedo *= 1.0 - 0.30 * exp(-hullDist / 0.35);                 // contact darkening at the plating

        // Sparse dark pebbles.
        vec2 cellP = floor(P.xz * 2.2);
        vec2 jitterP = vec2(hash12(cellP), hash12(cellP + 7.7));
        float pebble = step(0.88, hash12(cellP + 3.1)) *
                       (1.0 - smoothstep(0.02, 0.05, length(fract(P.xz * 2.2) - 0.2 - 0.6 * jitterP) / 2.2));
        albedo = mix(albedo, vec3(0.022, 0.021, 0.020), pebble * fadeOut(5.0, 14.0, viewDist));

        height = 0.050 * fbm2(P.xz * 2.3, 3) * fadeOut(10.0, 30.0, viewDist) +
                 0.022 * fbm2(P.xz * 6.1 + 2.0, 3) * fadeOut(4.0, 14.0, viewDist) +
                 0.004 * grainS * nearS + (0.030 * mound - 0.050 * hole) * burrowFade + 0.015 * pebble;
        rough = 0.97;
        f0 = 0.004;
    } else if (kind == KIND_SCALE) {
        // A dark porous core, fresh iron oxide on the lobes, and irregular
        // transverse growth rings. vUv.y is the distance from the root.
        float drip=clamp(vUv.y,0.,1.);
        float band=fbm3(P*vec3(7.8,21.,7.8),3);
        float cells=vnoise3(P*vec3(44.,17.,44.)+.63*band);
        float pores=vnoise3(P*123.+.63*band);
        float activity=smoothstep(.32,.82,.46*band+.41*vWear+.28*drip+.20*cells-.19);
        float pits=smoothstep(.58,.86,.6*pores+.4*cells);
        vec3 core=mix(vec3(.004,.003,.002),vec3(.028,.011,.006),band);
        vec3 hydrated=mix(vec3(.077,.018,.005),vec3(.233,.061,.012),cells);
        albedo=mix(core,hydrated,activity)*(.41+.77*band+.28*pores)*detailTint;
        albedo*=mix(.45,.97,smoothstep(.12,.87,drip))*(1.-.73*pits*nearFade);
        if(uSurveyReady!=0) {
            SamplePBR grit=readSurvey(P,Ng,0.,2.23,dpdx,dpdy);
            float tooth=dot(grit.base,vec3(.36,.47,.17));
            albedo*=clamp(.27+6.32*tooth,.12,1.9)*clamp(grit.cavity*grit.cavity,.2,1.);
            N=normalize(N+grit.slope*(2.7+2.1*nearFade));
        }
        height=(.006*band+.004*cells-.0025*pits)*fadeOut(3.,14.,viewDist);
        rough=.91+.06*pits;
        f0=.008;
        siltMax=0.;
    } else if (kind == KIND_RUSTICLE) {
        // ---------------- rusticles: icicles of iron oxide ----------------
        float along = vUv.y;                    // 0 at the root, 1 at the tip
        albedo = rusticleColour(along, vWear);
        albedo *= (0.72 + 0.56 * vnoise3(P * vec3(60.0, 14.0, 60.0))) * mix(vec3(1.0), detailTint, 0.5);
        height = 0.004 * vnoise3(P * vec3(90.0, 25.0, 90.0)) * fadeOut(1.0, 4.0, viewDist);
        rough = 0.93;
        f0 = 0.02;
        siltBias = -0.35;
    } else if (kind == KIND_DECK || kind == KIND_TIMBER) {
        // ---------------- forecastle / well deck: steel under what is left of the pine planking ----------------
        const float plankWidth = 0.127;
        float pu = P.x / plankWidth;
        float pf = fract(pu);
        float caulk = 1.0 - smoothstep(0.0, max(0.09, 1.5 * px / plankWidth), min(pf, 1.0 - pf));
        float wood = smoothstep(0.38, 0.62, fbm2(P.xz * vec2(0.8, 0.22) + 5.0, 3));       // where planks survive
        float lineFade = clamp(0.03 / max(px, 1e-4), 0.0, 1.0);
        // surveyWeather replaces the whole colour. Keep caulk relief
        // and the full procedural path for installations without maps.
        if(!surveyedDeck) {
            albedo = corrodedSteel(P, 0.4 * vWear) * detailTint;
            float plankTone = 0.75 + 0.5 * hash11(floor(pu) + 13.0);
            float woodGrain = 0.85 + 0.3 * vnoise2(vec2(pu * 9.0, P.z * 1.7));
            albedo = mix(albedo, vec3(0.074, 0.058, 0.043) * plankTone * woodGrain, 0.85 * wood);
            albedo *= 1.0 - 0.55 * caulk * wood * lineFade;
        }
        height = -0.005 * caulk * wood * lineFade;
        rough = 0.90;
        siltBias = 0.12;
        siltMax = 0.82;
    } else if (kind == KIND_ROCK) {
        // ---------------- glacial erratics and coal ----------------
        float n = fbm3(P * 3.1, 3);
        float coal = step(0.9, vWear);
        vec3 stone = mix(vec3(0.034, 0.033, 0.032), vec3(0.120, 0.108, 0.094), n) * (0.8 + 0.4 * vWear);
        albedo = mix(stone, vec3(0.012, 0.012, 0.013), coal) * detailTint;
        height = 0.012 * fbm3(P * 9.0, 2) * fadeOut(2.0, 8.0, viewDist);
        rough = mix(0.9, 0.55, coal);
        f0 = mix(0.03, 0.045, coal);
        siltBias = mix(0.18, -0.10, coal);
    } else if(kind==KIND_BIO) {
        float back=smoothstep(-.6,.65,Ng.y);
        albedo=mix(vec3(.052,.059,.047),vec3(.006,.013,.015),back);
        albedo*=mix(.63,1.14,smoothstep(.28,.87,vUv.x));
        rough=.53;
        f0=.009;
        N=Ng;
        siltMax=0.;
        if(vWear>.89) {
            albedo=vWear>.99?vec3(.0017):vec3(.052,.045,.033);
            rough=.24;
        }
    } else if ((kind>=KIND_BRASS && kind<=KIND_MIRROR) || kind==KIND_KEY_METAL) {
        // Small salvage details stay legible through roughness and hue.
        // They participate in shadows and extinction, never in emission.
        float scuff=fbm3(P*vec3(15.,9.,18.)+vWear*4.1,3);
        float pore=vnoise3(P*94.);
        float damage=smoothstep(.49,.77,.62*scuff+.21*pore+.32*vWear);
        float dust=smoothstep(.4,.98,Ng.y)*smoothstep(.26,.68,scuff)*vWear;
        albedo=mix(vec3(.275,.146,.043),vec3(.034,.088,.075),damage);
        f0=mix(.28,.033,damage);
        rough=mix(.31,.79,damage);
        height=.00032*(pore+.5*scuff)*nearFade;
        if(kind==KIND_ENAMEL) {
            albedo=mix(vec3(.265,.234,.182),vec3(.066,.048,.036),damage);
            rough=mix(.36,.81,damage);
            f0=.046;
            if(uRoomId==1 && vWear>.7) {
                // Opaque mineral residue on the remaining glass fragments.
                float crust=smoothstep(.32,.68,.6*scuff+.21*pore+.31*damage);
                albedo=mix(vWear>.9?vec3(.071,.094,.076):vec3(.186,.146,.075),vec3(.012,.018,.016),crust);
                rough=.31+.51*crust;
                f0=.071-.043*crust;
                dust*=.23;
                height*=.22;
            }
            if(uRoomId==2) {
                // The remaining prisms are cloudy and the old dial has
                // picked up water stains under its missing crystal.
                float warp=fbm3(vec3(P.xy*6.4,P.z*15.),3);
                float salt=smoothstep(.35,.75,.35*warp+.37*scuff+.24*pore+.12*damage);
                if(vWear>.86) {
                    albedo=mix(vec3(.066,.095,.088),vec3(.023,.039,.034),salt);
                    rough=.28+.41*salt;
                    f0=.074;
                } else {
                    float line=length(P.xy-vec2(.68,20.255));
                    float rim=smoothstep(.25,.496,line+.12*(pore-.52));
                    albedo=mix(vec3(.166,.132,.081),vec3(.032,.017,.007),.61*salt+.35*rim);
                    float drip=fbm2(vec2(P.x*24.,P.y*2.65)+warp*.54,3);
                    albedo*=1.-.47*smoothstep(.52,.81,.62*drip+.27*salt+.22*rim);
                    rough=.58+.25*salt;
                    f0=.023;
                }
                dust*=.3;
                height*=.31;
            }
            if(uRoomId==5 && vWear<.21) {
                // The tape message is skewed in world space. Local metric
                // coordinates keep bloom from the metal clips at the margins.
                vec2 uv=abs(vUv)/vec2(.259,.115);
                float edge=max(uv.x,uv.y);
                float pulp=fbm3(P*vec3(11.,37.,18.),3);
                float rot=smoothstep(.36,.78,.39*pore+.53*pulp+.2*scuff+.22*edge);
                float tide=smoothstep(.66,1.15,edge+.53*(pulp-.46));
                albedo=mix(vec3(.133,.102,.06),vec3(.058,.041,.021),.68*rot);
                albedo*=1.-.65*tide;
                height=.00014*pulp;
                rough=.89;
                f0=.012;
                dust*=.5;
            }
            if(uRoomId==5 && vWear>.57) {
                float leak=fbm3(P*vec3(28.,12.,19.),3);
                float dirt=smoothstep(.24,.75,.49*leak+.28*scuff+.17*pore+.15*vWear);
                albedo=mix(vec3(.164,.137,.084),vec3(.018,.017,.012),dirt);
                rough=.62+.22*dirt;
                f0=.019;
                height*=.31;
                dust*=.45;
            }
            if(uRoomId==4 && vWear>.90 && P.y>15.11 && P.y<15.70 && P.x<7.72) {
                vec2 uv=vec2(115.30-P.z,P.x-6.42);
                float grime=fbm3(P*vec3(3.8,4.7,3.1)+5.2,3);
                float stain=smoothstep(.44,.70,.59*grime+.29*scuff+.16*pore);
                if(vWear<.935) {
                    // Veined stone, with darkening around the dish, foot of
                    // the basin, watch and columns. All dimensions in metres.
                    float veins=fbm2(vec2(uv.x*4.+uv.y*2.7,uv.y*1.9)+1.9*grime,3);
                    float streak=1.-smoothstep(.012,.073,abs(veins+.055*(scuff-.5)-.424));
                    float lap=smoothstep(.27,.64,.68*grime+.32*scuff);
                    float bowl=length(uv-vec2(1.35,.745))-.11;
                    float dish=length(uv-vec2(.48,.855))-.228;
                    float jug=length(uv-vec2(-.012,.428))-.082;
                    float col=length(vec2(abs(uv.x-.84)-.526,uv.y-.37))-.072;
                    float watch=length(uv-vec2(.112,.715))-.082;
                    float base=min(min(bowl,dish),min(min(col,jug),watch));
                    float water=exp(-max(0.,base)*12.)*(.39+.61*scuff);
                    float rim=exp(-max(0.,base)*63.);
                    albedo=mix(vec3(.163,.134,.095),vec3(.053,.043,.031),.64*lap+.26*streak);
                    albedo=mix(albedo,vec3(.039,.018,.006),.63*water+.16*stain);
                    albedo*=1.-.48*rim-.16*streak;
                    rough=.52+.41*water;
                    f0=.013+.015*(1.-lap);
                    height+=.0008*streak+.0011*water;
                    dust*=.26;
                } else {
                    bool blue=vWear<.975;
                    vec3 glaze=blue?vec3(.009,.021,.045):vec3(.228,.196,.139);
                    float craze=1.-smoothstep(.0,.038,abs(fbm3(P*51.,2)-.467));
                    albedo=mix(glaze,vec3(.048,.025,.012),stain*(blue?.49:.68));
                    albedo*=1.-.22*craze*nearFade;
                    f0=.018+.017*(1.-stain);
                    rough=.41+.38*stain;
                    dust*=.46;
                    height*=.36;
                }
            }
        } else if(kind==KIND_LINEN) {
            float weave=.5+.5*sin(dot(P,vec3(461.,320.,207.)));
            albedo=mix(vec3(.19,.158,.108),vec3(.053,.058,.048),clamp(.48*vWear+.52*damage,0.,1.));
            albedo*=.86+.14*weave*nearFade;
            if(uRoomId==1) {
                float stain=fbm3(P*vec3(5.61,8.32,6.26),3);
                float water=smoothstep(.29,.71,.55*stain+.29*scuff+.22*pore);
                if(vWear>.70) {
                    // Sacking, with a pair of broken woven selvage stripes
                    // going around each bag. UV follows every gathered neck.
                    float band=abs(vUv.y-.312);
                    float dye=1.-smoothstep(.006,.017,min(band,abs(band-.044)));
                    float fold=sin(56.5487*vUv.x+.84*sin(23.*vUv.y)+.71*scuff);
                    float furrow=smoothstep(.46,.94,fold)*smoothstep(.19,.74,vUv.y);
                    float grain=.5+.5*cos(802.*vUv.x)*cos(423.*vUv.y);
                    float fibres=fadeOut(.0012,.0047,px);
                    float cuff=smoothstep(.51,.78,vUv.y);
                    albedo=mix(vec3(.135,.092,.045),vec3(.018,.022,.016),water);
                    albedo=mix(albedo,vec3(.014,.021,.018),dye*.66);
                    albedo*=(.74+.39*scuff+.24*(grain-.5)*fibres)*(1.-.27*furrow-.12*cuff);
                    height+=.008*furrow+.0011*grain*fibres;
                } else if(vWear<.32) {
                    // Soft, nearly black leather over the surviving springs.
                    float seam=1.-smoothstep(.002,.022,abs(vUv.x-.25));
                    albedo=mix(vec3(.068,.018,.006),vec3(.016,.009,.006),water);
                    albedo*=.63+.53*pore+.27*seam;
                    height+=.001*seam+.00048*pore;
                } else albedo*=.26;
                dust*=.64;
            }
            if(uRoomId==5) {
                float blot=fbm3(P*vec3(8.3,6.78,8.1),3);
                albedo=mix(vec3(.094,.076,.038),vec3(.015,.015,.011),smoothstep(.21,.78,.29*scuff+.69*blot));
                height+=.00045*blot;
            }
            if(uRoomId==4) {
                float damp=fbm3(P*vec3(2.9,3.8,2.4)+vec3(16.,48.,2.7),3);
                float rot=smoothstep(.35,.68,.4*scuff+.65*damp+.15*(pore-.5));
                albedo=mix(vec3(.069,.055,.038),vec3(.011,.015,.012),rot)*(.81+.25*weave);
                height=.0014*scuff+.00031*weave*nearFade;
                if(vWear>.201 && vWear<.26) {
                    float folds=smoothstep(.15,.9,damp);
                    float stripe=1.-smoothstep(.008,.032,abs(vUv.y-.77));
                    float petals=.5+.5*cos(117.*vUv.x+1.3*cos(28.*vUv.y));
                    float flowers=smoothstep(.53,.86,petals*(.6+.4*cos(34.*vUv.y)));
                    albedo=mix(vec3(.025,.013,.008),vec3(.099,.034,.016),folds);
                    albedo*=.94+.21*flowers;
                    albedo=mix(albedo,vec3(.14,.09,.042),.71*stripe);
                    albedo*=1.-.57*rot;
                }
                if(vWear<.2) {
                    // Embroidered selvage in cloth coordinates. Dampen
                    // individual threads when they no longer span a pixel.
                    float edging=min(vUv.x,1.-vUv.x);
                    float lines=1.-smoothstep(.003,.015,abs(edging-.103));
                    float braid=1.-smoothstep(.01,.046,abs(edging-.19-.043*sin(63.*vUv.y)));
                    float hem=max(lines,braid*.78);
                    float warp=.5+.5*cos(vUv.x*460.)*sin(vUv.y*800.);
                    albedo=mix(vec3(.127,.092,.055),vec3(.024,.018,.011),rot);
                    albedo=mix(albedo,vec3(.036,.011,.004),hem*.85);
                    albedo*=.87+.26*warp*fadeOut(.001,.004,px);
                    height=.0015*hem+.0007*scuff;
                    dust=.1*damage;
                }
            }
            if(uRoomId==1) {
                float wet=smoothstep(.29,.71,.53*scuff+.31*pore+.33*damage);
                albedo*=mix(vec3(.91,.88,.77),vec3(.41,.38,.35),wet);
                dust*=.43;
            }
            bool leather=uRoomId==1 && vWear<.32;
            f0=leather?.036:.019;
            rough=leather?.67:.91;
        } else if(kind==KIND_GARNET) {
            // Facet-dependent absorption. Keep the polished crown free of patina.
            albedo=mix(vec3(.241,.003,.012),vec3(.030,.001,.005),clamp(vWear+.14*scuff,0.,1.));
            N=Ng; f0=.041; rough=.215+.043*damage; height=0.; dust=0.;
        } else if(kind==KIND_MIRROR) {
            float silver=smoothstep(.315,.62,scuff+.21*pore-.33*vWear);
            float flake=smoothstep(.36,.67,fbm3(P*4.51,4)+.17*(pore-.51));
            albedo=mix(vec3(.022,.016,.009),vec3(.060,.078,.077),silver*flake);
            vec2 oval=vec2(.84+P.z-115.30,P.y-15.915)/vec2(.43,.596);
            float eroded=smoothstep(.52,1.12,length(oval)+.21*(scuff-.45));
            float stain=fbm2(vec2(37.*P.z,3.8*P.y)+.35*pore,3);
            float patina=smoothstep(.48,.88,.44*stain+.32*eroded+.27*scuff+.23*flake);
            albedo=mix(albedo*vec3(.72,.77,.78),vec3(.039,.021,.009),patina);
            albedo*=.61+.23*silver;
            f0=.009+.019*silver*(1.-patina);
            rough=mix(.50,.90,clamp(.46*eroded+.63*patina,0.,1.));
            dust=.04*patina;
            height*=.29;
        }
        if(kind==KIND_BRASS && uRoomId==1 && vWear>.37) {
            float dirt=smoothstep(.21,.67,.68*scuff+.24*pore+.16*damage);
            albedo=mix(albedo*.51,vec3(.022,.034,.025),.74*dirt);
            f0=min(f0,.069)*(1.-.56*dirt);
            rough=max(.55,rough+.09*dirt);
        }
        if(kind==KIND_BRASS && uRoomId==4 && vWear>=.31) {
            float stain=fbm3(P*vec3(6.,2.,6.)+vWear,2);
            float patina=smoothstep(.31,.76,.57*stain+.24*scuff+.29*pore);
            albedo=mix(albedo*vec3(.76,.65,.48),vec3(.018,.041,.032),.70*patina);
            f0*=.61-.35*patina;
            rough=clamp(rough+.22*patina,.48,.93);
        }
        if(kind==KIND_BRASS && uRoomId==4 && vWear<.31) {
            albedo=mix(vec3(.48,.276,.061),vec3(.15,.081,.022),.6*damage);
            rough=.39+.16*damage;
            f0=.18;
        }
        if(kind==KIND_KEY_METAL) {
            float exposed=smoothstep(.30,.80,.43*scuff+.47*pore+.29*vWear);
            float tarnish=smoothstep(.39,.72,.49*damage+.52*exposed+.13*vWear);
            float contact=1.-smoothstep(.05,.62,Ng.y);
            albedo=mix(vec3(0.155,0.078,0.019),vec3(.039,.045,.022),0.69*tarnish);
            albedo*=1.-.21*contact;
            rough=0.51+.22*tarnish;
            f0=mix(0.055,.025,tarnish);
        }
        albedo=mix(albedo,vec3(.093,.087,.07),.54*dust);
        albedo*=.77+.37*scuff+.11*pore;
        siltMax=kind==KIND_GARNET?0.:.16;
    } else if (kind==KIND_BRONZE) {
        // Fine copper windings, gauge rims and ornate fittings. Non-metallic
        // turquoise deposits interrupt the more reflective copper surface.
        float roughCast=fbm3(P*vec3(5.2,4.9,6.8)+vWear*1.12,3);
        float bloom=smoothstep(.53,.795,.77*roughCast+.20*vnoise3(P*32.)+.17*vWear);
        albedo=mix(vec3(.097,.044,.012),vec3(.028,.074,.055),bloom);
        albedo*=mix(vec3(1.),detailTint,.79)*(.61+.75*roughCast);
        f0=mix(.113,.021,bloom);
        rough=mix(.46,.86,bloom);
        height=.00065*vnoise3(P*55.)*nearFade;
        if(uRoomId==1 && vWear>.47) {
            float run=fbm3(P*vec3(17.41,5.34,12.8),3);
            float tarnish=smoothstep(.33,.68,.59*run+.23*roughCast+.2*bloom);
            albedo=mix(albedo*.64,vec3(.016,.023,.017),.85*tarnish);
            f0*=.61-.33*tarnish;
            rough=mix(rough,.84,.24+.53*tarnish);
        }
        if(uRoomId==2 && vWear>.66 && P.z>80.7) {
            // The worn iron railing has traces of plated ornament.
            // Keep brighter brass on the dial, protected by its fascia.
            float patina=smoothstep(.22,.74,.54*roughCast+.21*bloom+.28*vnoise3(P*63.));
            albedo=mix(albedo*.42,vec3(.011,.027,.018),.82*patina);
            f0*=.37-.18*patina;
            rough=mix(rough,.86,.72);
        }
        if(uRoomId==4) {
            float scale=smoothstep(.31,.72,.55*roughCast+.37*vnoise3(P*67.)+.23*bloom);
            albedo=mix(albedo,vec3(.016,.031,.021),.66*scale);
            rough=mix(rough,.83,.56*scale);
            f0*=.83-.45*scale;
        }
        siltMax=.26;
        suitDamping=.8;
    } else if(kind>=KIND_SUB_HULL && kind<=KIND_SUB_LENS) {
        // Active vehicle coatings: fine, local scuffs on maintained paint,
        // with high-visibility bands on the shoulders of the pressure hull.
        vec3 q=vRestPos;
        float grains=vnoise3(q*97.);
        float wear=fbm3(q*vec3(6.,21.,8.)+vWear*5.7,3);
        float flake=smoothstep(.76,.88,.53*grains+.47*wear);
        vec3 yellow=vec3(.61,.267,.016);
        vec3 rubber=vec3(.014,.022,.026);
        vec3 steel=vec3(.086,.102,.111);
        albedo=mix(steel,rubber,smoothstep(.13,.26,vWear));
        rough=.44+.15*wear;
        f0=.056;
        if(kind==KIND_SUB_HULL) {
            float band=1.-smoothstep(.120,.127,abs(q.y-.51));
            band+=1.-smoothstep(.016,.023,abs(q.y-.297));
            albedo=mix(vec3(.362,.395,.36),yellow,band);
            if(q.y<-.67) albedo=mix(steel,rubber,.36);
            if(abs(q.y+.63)<.027)albedo=yellow;
            rough=.32+.16*wear;
            f0=.036;
        }
        if(kind==KIND_SUB_TRIM)albedo=yellow;
        if(kind==KIND_SUB_LENS) {
            albedo=rubber;
            emission=(q.x>0.?vec3(.15,2.1,1.35):vec3(2.8,.31,.043))*.84;
        }
        albedo=mix(albedo,steel,.82*flake)*(.81+.26*wear+.10*grains);
        N=Ng;
        siltMax=0.;
    } else if (kind == KIND_EMISSIVE) {
        // ---------------- lamp lenses / glowing heads ----------------
        // These are the light sources themselves. The colour is warm-white LED / HMI,
        // bright enough that the bloom pass turns it into a glare blob (as on real footage).
        albedo = vec3(0.0);
        rough = 1.0;
        f0 = 0.0;
        siltMax = 0.0;
        siltBias = -1.0;
        emission = vec3(26.0, 24.6, 22.5);
    } else if (kind == KIND_LINING) {
        // The backing is rough and nearly unpainted. Retain a few
        // pale flakes on the bent sheets closer to the opening.
        float age=vnoise3(P*vec3(3.8,1.6,4.6))*.63+vnoise3(P*13.)*.37;
        float peel=smoothstep(.33,.75,age+.15*vWear);
        vec3 dark=mix(vec3(.011,.009,.006),vec3(.041,.019,.009),peel);
        albedo=dark*detailTint;
        if(uSurveyReady!=0) {
            SamplePBR rust=readSurvey(P,Ng,0.,1.28,dpdx,dpdy);
            float pit=clamp(.21+4.12*rust.base.r,.27,1.31);
            albedo=mix(dark,dark*(.22+rust.base*5.7),.73)*pit*rust.cavity;
            N=normalize(N+rust.slope*1.71);
        }
        albedo*=.24+.51*vWear;
        f0=.002+.005*vWear;
        rough=.96-.11*peel;
        height=.002*peel;
        siltMax=0.;
    } else if (kind == KIND_VOID) {
        // ---------------- openings into the unlit interior ----------------
        albedo = vec3(0.003);
        rough = 1.0;
        f0 = 0.0;
        siltMax = 0.0;
        N = Ng;
    } else if (kind == KIND_SUIT) {
        // ---------------- ADS suit / first-person rig ----------------
        // Dark neoprene + worn armour plate. The helmet lamps sit ~0.5 m away, so the
        // 1/r^2 response would blow the arms out; the suit is deliberately low-albedo and
        // rough, and the diffuse response is damped so the scene behind keeps its exposure.
        albedo = mix(vec3(0.020, 0.021, 0.023), vec3(0.055, 0.052, 0.046), vWear) * detailTint;
        rough = clamp(0.82 + 0.10 * detailRough, 0.6, 1.0);
        f0 = 0.030;
        siltMax = 0.10;
        height = 0.0;
        suitDamping = 0.104;
    } else if (kind == KIND_SUIT_AMBER) {
        // Warm painted accents on the rig (tool housings, lamp bezels).
        albedo = vec3(0.30, 0.19, 0.055) * detailTint;
        rough = 0.6;
        f0 = 0.04;
        siltMax = 0.05;
        suitDamping = 0.157;
    } else {
        // ---------------- generic corroded steel: fittings, rails, anchors, stem ----------------
        float knob = fbm3(P * 17.0, 2);
        if(ironUndercoat) {
            // Only a thin undercoat shows through the mapped iron. Keep
            // wear and the relief signal, leave patch colour to the maps.
            float stain=smoothstep(.31,.88,knob+.49*vWear-.06);
            albedo=mix(kRustBrown*.85,kRustRed,stain*.86)*detailTint;
        } else {
            albedo = corrodedSteel(P, vWear) * detailTint;
            albedo = mix(albedo,kRustRed*(.8+.5*knob),.22*smoothstep(.50,.80,knob));
        }
        siltMax = 0.74;
        height = 0.006 * knob * fadeOut(1.5, 6.0, viewDist);
        rough = clamp(0.82 * (0.85 + 0.3 * detailRough), 0.05, 1.0);
    }

    surveyWeather(P, Ng, kind, viewDist, vWear, aperture, albedo, N, rough, f0, height);
    if (uSurveyReady == 0 && kind != KIND_SEDIMENT && siltMax > 0.0 && Ng.y > 0.25) {
        // Marine snow settles on everything that faces up.
        float up = smoothstep(0.25, 0.85, Ng.y);
        float siltNoise = fbm3(P * 1.3 + 40.0, 3);
        float siltFine = vnoise3(P * 9.0 + 11.0);
        float silt = up * smoothstep(0.30, 0.62, 0.8 * siltNoise + 0.2 * siltFine + siltBias + 0.25 * up);
        // On the wreck the dusting is half sediment, half rust flakes.
        vec3 dust = mix(kSilt, kRustBrown * 2.4, 0.42 + 0.25 * siltFine) * (0.78 + 0.34 * siltNoise);
        albedo = mix(albedo, dust * mix(vec3(1.0), detailTint, 0.5), siltMax * silt);
        rough = mix(rough, 0.97, silt);
        f0 = mix(f0, 0.004, silt);
        height *= 1.0 - 0.6 * silt;
    }
    // Material attached to the three mounted finds. Abrasion opens
    // connected gaps through the sediment crust as the jet sweeps it.
    if(uResidue>.0001) {
        float grain=vnoise3(P*115.);
        float crust=.53*fbm3(P*11.,3)+.29*grain+.18*vnoise3(P*4.8);
        // Burial concentrates in upward-facing pockets. Upright and
        // underslung parts retain patches of exposed metal before any jet.
        float shelter=smoothstep(-.44,.84,Ng.y);
        float stay=smoothstep(.77,1.04,crust+uResidue*(.24+.23*shelter)+.04*Ng.y);
        stay*=smoothstep(.0,.21,uResidue);
        vec3 sand=mix(vec3(.061,.049,.034),vec3(.223,.199,.147),grain)*(.57+.70*crust);
        sand*=vec3(.61,.59,.49);
        albedo=mix(albedo,sand,stay);
        height=mix(height,.0021*crust,stay);
        f0=mix(f0,.014,stay);
        rough=mix(rough,.94,stay);
    }
    N = bumpNormal(P, N, height);
    if(uMovingCase!=0) {
        P=vWorldPos;
        Ng=mat3(uModel)*Ng;
        N=mat3(uModel)*N;
    }
    // Never let a detail normal face away from the viewer (avoids black speckle).
    float NdotV = dot(N, V);
    if (NdotV < 0.02) {
        N = normalize(N + V * (0.02 - NdotV));
        NdotV = 0.02;
    }

    // ---------------- lighting ----------------
    const float sigma2 = 0.30;                       // Oren-Nayar roughness^2 (rad^2): dusty surfaces
    const float onA = 1.0 - 0.5 * sigma2 / (sigma2 + 0.33);
    const float onB = 0.45 * sigma2 / (sigma2 + 0.09);
    float a = max(rough * rough, 0.004);
    float a2 = a * a;
    float rotation = 6.2831853 * interleavedGradientNoise(gl_FragCoord.xy +
                                                         vec2(5.588238, 3.117331) * float(uFrameIndex % 64));
    vec3 diffuseSum = vec3(0.0);
    vec3 specularSum = vec3(0.0);
    vec3 fillSum = vec3(0.0);
    for (int i = 0; i < MAX_LIGHTS; ++i) {
        // The two unshadowed fills never reach the sealed rooms.
        if (uLightColor[i].w < 0.5 || (uRoomId>0 && (i==2 || i==3))) continue;
        vec3 L;
        float lightDist;
        vec3 E = lightIrradiance(i, P, L, lightDist);
        if (max(E.r, max(E.g, E.b)) < 1e-7) continue;
        E *= waterTransmittance(lightDist + viewDist);
        if (uRoomId>0) {
            if(i<2) E*=uRoomId==1?.38:.53;
            // The pair of work lights is offset from the lens. Keep a
            // stronger key on one side so the shadows model the subject.
            else {
                float reach=mix(1.,uRoomId==3?3.4:2.25,smoothstep(1.5,6.5,lightDist));
                E*=reach*(i==4?1.28:.58);
            }
        }
        fillSum += E;
        float NdotL = dot(N, L);
        if (NdotL <= 0.0 || dot(Ng, L) <= 0.0) continue;
        float shadow = shadowPCSS(i, P, Ng, rotation);
        if (shadow <= 0.0) continue;

        float sON = dot(L, V) - NdotL * NdotV;
        float tON = sON > 0.0 ? max(NdotL, NdotV) : 1.0;
        float diffuse = NdotL * (onA + onB * sON / tON) / kPi;

        vec3 H = normalize(L + V);
        float NdotH = max(dot(N, H), 0.0);
        float VdotH = max(dot(V, H), 0.0);
        float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
        float D = a2 / (kPi * denom * denom);
        float vis = 0.5 / max(mix(2.0 * NdotL * NdotV, NdotL + NdotV, a), 1e-4);
        float F = f0 + (1.0 - f0) * pow(1.0 - VdotH, 5.0);

        diffuseSum += E * (shadow * diffuse);
        // The broad lamp reflector subtends a large solid angle at
        // arm's length. Avoid turning a whole polished facet white.
        float peak=kind==KIND_GARNET?.029:4.;
        specularSum += E * (shadow * min(D * vis * F * NdotL, peak));
    }
    // Interior fill: flooded wreck rooms still scatter light around (suspended silt,
    // painted bulkheads); this keeps the inside readable without touching the exterior.
    vec3 interiorAmbient=vec3(0.);
    if (uRoomId>0) {
        // Cold scattered light under each breach, fading away from its
        // projected footprint. Primary highlights still use PCSS.
        vec3 mouth = uRoomId==1 ? vec3(0,8.98,42.9) : uRoomId==2 ? vec3(0,21.19,84.) :
                     uRoomId==3 ? vec3(0,18.98,95.) : (uRoomId==4 ? vec3(12.56,15.64,115.3) : vec3(0,23.1,130.8));
        vec3 d = mouth - P;
        vec2 radius = uRoomId==2 ? vec2(4.8,5.1) : (uRoomId==5 ? vec2(1.97,1.84) : vec2(2.97,2.5));
        float key=exp(-length(d.xz/(radius+.20*abs(d.y))))*exp(-.073*abs(d.y));
        if (uRoomId==4) {
            key=exp(-length(d.yz/(vec2(1.30,1.74)+.18*abs(d.x))))*exp(-.23*abs(d.x));
        }
        float facing=clamp(dot(Ng,d/max(.05,length(d))),0.,1.);
        float bounce=.22+.78*facing;
        interiorAmbient=vec3(.008,.017,.021)*(.38+.62*max(Ng.y,0.)) +
            vec3(.032,.115,.17)*key*bounce;
        if(uRoomId==1) {
            // Sum two soft solid angles. Switching to the closer opening
            // makes the fill on a rib step discontinuously at mid-span.
            vec3 other=vec3(0,8.995,49.2)-P;
            float gain=exp(-length(other.xz/(vec2(2.82,2.29)+.20*abs(other.y)))-.073*abs(other.y));
            float w=.22+.78*max(0.,dot(Ng,other/max(.05,length(other))));
            interiorAmbient+=vec3(.032,.115,.17)*gain*w;
            interiorAmbient*=.84;
        }
        interiorAmbient*=waterTransmittance(viewDist);
    } else if (kind==KIND_STEEL || kind==KIND_DECK || kind==KIND_SUIT_AMBER) {
        interiorAmbient=vec3(.012,.022,.024)*uInteriorFill;
    }
    // A short return from the bright facing wall into a recess. Fade
    // towards the jambs. With the lamps off this contributes no light.
    if(kind==KIND_LINING) {
        vec2 edge=min(vUv,1.-vUv);
        float sky=smoothstep(0.,.23,min(edge.x,edge.y));
        interiorAmbient=fillSum*(.006+.020*sky)*mix(.55,1.,vWear);
    }
    vec3 ambient=probeAmbient(P,Ng);
    if(uRoomId>0) {
        // The probe lattice spans decks. Reject the strong unoccluded light
        // leaking through the ceiling at the edge of a room.
        float occ=uRoomId==3 ? .71 : (uRoomId==1?.78:.56);
        if (uRoomId==4) {
            // Contact under the frame, vanity and trunks. Match the
            // asymmetric drifts rather than darkening the whole room.
            vec2 uv=vec2(115.30-P.z,P.x-6.42);
            vec2 bedD=abs(uv-vec2(-1.70,1.58))-vec2(.78,1.11);
            vec2 washD=abs(uv-vec2(.84,.64))-vec2(.98,.47);
            vec2 trunkD=abs(uv-vec2(2.58,1.145))-vec2(.67,.475);
            float contact=min(length(max(bedD,0.)),min(length(max(washD,0.)),length(max(trunkD,0.))));
            float rim=exp(-max(0.,3.78-abs(uv.x))*4.)+exp(-max(0.,uv.y)*4.);
            float low=1.-smoothstep(14.35,14.86,P.y);
            float ao=1.-low*clamp(.65*exp(-contact*6.1)+.44*rim,0.,.78);
            ambient*=ao*.76;
            interiorAmbient*=ao;
            fillSum*=ao;
            if(kind==KIND_DRIFT) diffuseSum*=.60+.40*ao;
        }
        ambient*=occ;
        fillSum*=.78;
        interiorAmbient*=uRoomId==3 ? 1.66 : (uRoomId==5?.78:1.32);
    }
    vec3 radiance = (albedo * (diffuseSum + fillSum * (uFill / kPi) + ambient + interiorAmbient) + specularSum) * suitDamping + emission;

    // ---------------- twin scaling lasers (10 cm apart, red, 650 nm) ----------------
    if (uLaserOn != 0) {
        vec3 rel = P - uCameraPos;
        float alongAxis = dot(rel, uCameraForward);
        if (alongAxis > 0.25 && alongAxis < 30.0) {
            float beam = 0.0;
            for (int k = 0; k < 2; ++k) {
                vec3 q = rel - uCameraRight * (k == 0 ? -0.05 : 0.05);
                vec3 perp = q - uCameraForward * dot(q, uCameraForward);
                float d2 = dot(perp, perp);
                float r0 = 0.005;
                float r = max(r0, 0.8 * px);
                beam += exp(-d2 / (r * r)) * (r0 * r0) / (r * r) + 0.02 * exp(-sqrt(d2) / (4.0 * r0));
            }
            float out2back = exp(-uLaserExtinction * 2.0 * viewDist);
            radiance += vec3(1.0, 0.012, 0.004) * (40.0 / kPi) * (0.35 + 0.65 * albedo.r / 0.2) * beam * out2back;
        }
    }

    if (uDebugView == 1) radiance = albedo;
    else if (uDebugView == 2) radiance = N * 0.5 + 0.5;
    else if (uDebugView == 3) radiance = diffuseSum * 0.18 + specularSum;

    oColor = vec4(radiance, 1.0);
    oGBuffer = vec4(Ng * 0.5 + 0.5, rough);
}
