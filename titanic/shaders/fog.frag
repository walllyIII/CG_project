#version 460 core
// Half-resolution screen-space single scattering for the two ROV LED spot lights.
//
// OUTPUT CONTRACT (also documented in engine/atmosphere.hpp):
//   rgb = in-scattered radiance (linear HDR, per channel)
//   a   = view transmittance T_view = exp(-sigma_t * marched distance), NOT 1-T.
// The opaque pass owns surface-to-camera extinction (surface.frag multiplies its
// radiance by exp(-sigma_t*d)), so the composite only ADDS the up-sampled scatter
// (dst = sceneHdr + scatter) with a depth-aware bilateral up-sample of this target.
//
// Per step: sigma_s * phase * L_light * T_view_so_far * ds, where
//   L_light = lightColor * spotCone * 1/(d^2+eps) * shadowVisibility * exp(-sigma_t*d).
// Steps are distributed quadratically (denser near the camera), dithered with
// interleaved gradient noise.
in vec2 vUv;
out vec4 fragColor;

uniform mat4 uInvViewProj;
uniform vec3 uCameraPos;

uniform sampler2D uSceneDepth;
uniform sampler2D uShadowMap0;
uniform sampler2D uShadowMap1;
uniform int uShadowsOn;

uniform mat4 uLightViewProj[2];
uniform vec3 uLightPos[2];
uniform vec3 uLightDir[2];
uniform vec3 uLightColor[2];
uniform float uLightCosInner[2];
uniform float uLightCosOuter[2];
uniform float uLightRange[2];

uniform vec3 uSigmaS;
uniform vec3 uSigmaT;
uniform vec3 uScatterScale;   // artistic calibration of the in-scatter magnitude
uniform float uG1;
uniform float uG2;
uniform float uPhaseW;
uniform float uTime;

const float PI = 3.14159265359;
const int kSteps = 32;
const float kNear = 0.2;        // metres in front of the camera
const float kMaxDist = 60.0;    // march cap when the scene depth is sky / very far
// Offset along the light propagation used for the volume shadow test: kills any
// depth-compare acne without peter-panning anything visible.
const float kShadowOffset = 0.12;
// The ROV lamp is an extended source, not a mathematical point: clamping the
// inverse-square distance stops the first few centimetres from producing a
// non-physical 1/d^2 spike. Cone and phase still use the true direction.
const float kLampRadius = 0.6;

float ign(vec2 p) {
    return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715))));
}

// Henyey-Greenstein, normalised over the sphere (integral = 1).
float hg(float c, float g) {
    float g2 = g * g;
    float d = 1.0 + g2 - 2.0 * g * c;
    return (1.0 - g2) / (4.0 * PI * d * sqrt(max(d, 1e-7)));
}

float tthg(float c) {
    return uPhaseW * hg(c, uG1) + (1.0 - uPhaseW) * hg(c, uG2);
}

// 1 = lit, 0 = occluded. Out of the shadow projection = visible.
float shadowVisibility(int i, vec3 p) {
    vec4 clip = uLightViewProj[i] * vec4(p + uLightDir[i] * kShadowOffset, 1.0);
    if (clip.w <= 1e-4) return 1.0;
    vec3 proj = clip.xyz / clip.w;
    proj = proj * 0.5 + 0.5;
    if (proj.z <= 0.0 || proj.z >= 1.0) return 1.0;
    if (proj.x <= 0.0 || proj.x >= 1.0 || proj.y <= 0.0 || proj.y >= 1.0) return 1.0;
    float stored = (i == 0) ? texture(uShadowMap0, proj.xy).r : texture(uShadowMap1, proj.xy).r;
    return (proj.z > stored + 1e-5) ? 0.0 : 1.0;
}

void main() {
    // --- scene depth at this half-res pixel: nearest of the 2x2 full-res block ---
    ivec2 fullRes = textureSize(uSceneDepth, 0);
    ivec2 base = ivec2(gl_FragCoord.xy) * 2;
    float dScene = 1.0;
    dScene = min(dScene, texelFetch(uSceneDepth, min(base + ivec2(0, 0), fullRes - 1), 0).r);
    dScene = min(dScene, texelFetch(uSceneDepth, min(base + ivec2(1, 0), fullRes - 1), 0).r);
    dScene = min(dScene, texelFetch(uSceneDepth, min(base + ivec2(0, 1), fullRes - 1), 0).r);
    dScene = min(dScene, texelFetch(uSceneDepth, min(base + ivec2(1, 1), fullRes - 1), 0).r);

    vec2 ndc = vUv * 2.0 - 1.0;
    vec4 wFar = uInvViewProj * vec4(ndc, 1.0, 1.0);
    vec3 rayDir = normalize(wFar.xyz / wFar.w - uCameraPos);

    float sceneDist;
    if (dScene >= 0.99999) {
        sceneDist = kMaxDist;
    } else {
        vec4 wPos = uInvViewProj * vec4(ndc, dScene * 2.0 - 1.0, 1.0);
        sceneDist = length(wPos.xyz / wPos.w - uCameraPos);
    }
    float tMax = min(sceneDist, kMaxDist);
    if (tMax <= kNear) {
        fragColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    // Interleaved gradient noise dither; shifted every frame so the 32-step
    // banding dissolves into fine noise in motion (and under the post grain/bloom).
    float jitter = ign(gl_FragCoord.xy + vec2(5.588238 * fract(uTime * 60.0)));
    float invSteps = 1.0 / float(kSteps);

    vec3 trans = vec3(1.0);    // view transmittance accumulated so far
    vec3 scatter = vec3(0.0);
    float span = tMax - kNear;

    for (int i = 0; i < kSteps; ++i) {
        float u0 = (float(i) + jitter) * invSteps;
        float u1 = (float(i) + 1.0 + jitter) * invSteps;
        float t0 = kNear + span * u0 * u0;
        float t1 = kNear + span * u1 * u1;
        float ds = t1 - t0;
        float t = 0.5 * (t0 + t1);
        vec3 p = uCameraPos + rayDir * t;

        vec3 Lsum = vec3(0.0);
        for (int l = 0; l < 2; ++l) {
            vec3 toLight = uLightPos[l] - p;
            float d = length(toLight);
            if (d > uLightRange[l]) continue;
            vec3 lightToPoint = -toLight / d;               // propagation direction
            float cosCone = dot(uLightDir[l], lightToPoint);
            float spot = smoothstep(uLightCosOuter[l], uLightCosInner[l], cosCone);
            if (spot <= 0.0) continue;
            float vis = (uShadowsOn != 0) ? shadowVisibility(l, p) : 1.0;
            if (vis <= 0.0) continue;
            // Phase: angle between the view ray and the light propagation direction.
            float cosT = dot(rayDir, lightToPoint);
            float phase = tthg(cosT);
            vec3 Tlight = exp(-uSigmaT * d);
            float dAtt = max(d, kLampRadius);
            Lsum += uLightColor[l] * (spot * vis / (dAtt * dAtt)) * Tlight * phase;
        }

        scatter += trans * uSigmaS * Lsum * ds;
        trans *= exp(-uSigmaT * ds);
        if (max(trans.r, max(trans.g, trans.b)) < 1.5e-3) break;
    }

    scatter *= uScatterScale;
    float tLum = dot(trans, vec3(0.2126, 0.7152, 0.0722));
    fragColor = vec4(scatter, tLum);
}
