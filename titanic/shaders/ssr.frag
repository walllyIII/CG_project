#version 460 core
// =============================================================================
// ssr.frag - screen-space reflections for the wet, low-roughness surfaces (W6).
//
// pass 0 (half res): reconstruct the world position from the scene depth, read the world
//   normal + roughness from the opaque-pass G-buffer, ray-march the reflected view ray
//   against the depth buffer and colour the hit from the resolved HDR scene. The ray is
//   jittered inside a roughness-sized cone so rougher (but still wet) surfaces get a
//   soft reflection. Only surfaces below uMaxRoughness reflect, downward-facing sediment
//   is excluded, and the Fresnel term makes grazing angles mirror-like.
// pass 1 (full res): depth-aware bilateral upsample of the half-res reflection and
//   additive composite onto the scene. A miss adds nothing: the probe GI already supplies
//   the ambient, so "fallback to probes" needs no second lookup.
// =============================================================================
in vec2 vUv;
layout(location = 0) out vec4 oColor;

uniform int uPass;
uniform sampler2D uScene;
uniform sampler2D uDepth;
uniform sampler2D uGBuffer;      // rgb = world normal * 0.5 + 0.5, a = roughness
uniform sampler2D uReflection;   // pass 1: half-res reflection (rgb premultiplied by weight, a = weight)
uniform mat4 uInvViewProj;
uniform mat4 uViewProj;
uniform vec3 uCameraPos;
uniform vec3 uCameraForward;
uniform vec2 uResolution;
uniform float uMaxRoughness;
uniform float uStrength;
uniform int uFrameIndex;

const float kMaxDistance = 6.0;

vec3 worldAt(vec2 uv, float depth) {
    vec4 w = uInvViewProj * vec4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    return w.xyz / w.w;
}

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

void main() {
    if (uPass == 0) {
        vec2 uv = clamp(vUv, vec2(0.0), vec2(1.0));
        float depth = texture(uDepth, uv).r;
        if (depth >= 0.9999) {
            oColor = vec4(0.0);
            return;
        }
        vec4 gb = texture(uGBuffer, uv);
        vec3 N = normalize(gb.xyz * 2.0 - 1.0);
        float rough = gb.a;
        // wetness: smooth surfaces only; a downward normal means sediment-covered underside.
        float wet = 1.0 - smoothstep(uMaxRoughness * 0.80, uMaxRoughness, rough);
        float upMask = smoothstep(-0.70, -0.25, N.y);
        vec3 P = worldAt(uv, depth);
        vec3 V = normalize(P - uCameraPos);
        float facing = clamp(dot(-V, N), 0.0, 1.0);
        if (facing < 0.02) {
            oColor = vec4(0.0);
            return;
        }
        float fresnel = 0.04 + 0.96 * pow(1.0 - facing, 5.0);
        float weight = wet * upMask * fresnel * uStrength;
        if (weight < 0.002) {
            oColor = vec4(0.0);
            return;
        }

        // Roughness-weighted ray: jitter inside a cone around the mirror direction.
        vec3 R = reflect(V, N);
        vec3 tangent = normalize(cross(R, abs(R.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0)));
        vec3 bitangent = cross(R, tangent);
        float rnd = hash12(gl_FragCoord.xy + float(uFrameIndex % 64) * 13.7);
        const float cone = rough * rough * 0.65 * sqrt(rnd);   // sharper for near-mirror wet metal
        R = normalize(R + (tangent * cos(rnd * 6.2831853) + bitangent * sin(rnd * 6.2831853)) * cone);

        vec3 hitColor = vec3(0.0);
        float hitWeight = 0.0;
        float t = 0.0;
        float stepSize = 0.05 + 0.02 * rnd;
        for (int i = 0; i < 28; ++i) {
            t += stepSize;
            stepSize *= 1.14;
            if (t > kMaxDistance) break;
            if (t < 0.22) continue;   // never hit the surface the ray starts on (self-occlusion)
            vec3 sp = P + N * 0.05 + R * t;
            vec4 clip = uViewProj * vec4(sp, 1.0);
            if (clip.w <= 0.0) break;
            vec2 suv = clip.xy / clip.w * 0.5 + 0.5;
            if (suv.x < 0.0 || suv.x > 1.0 || suv.y < 0.0 || suv.y > 1.0) break;
            float ds = texture(uDepth, suv).r;
            if (ds >= 0.9999) continue;
            vec3 sceneP = worldAt(suv, ds);
            float rayForward = dot(sp - uCameraPos, uCameraForward);
            float sceneForward = dot(sceneP - uCameraPos, uCameraForward);
            float thickness = max(0.30, 0.10 * sceneForward);
            if (rayForward > sceneForward + 0.02 && rayForward < sceneForward + thickness) {
                float edge = smoothstep(0.0, 0.06, min(min(suv.x, 1.0 - suv.x), min(suv.y, 1.0 - suv.y)));
                float distanceFade = clamp(1.0 - t / kMaxDistance, 0.25, 1.0);
                hitWeight = weight * edge * distanceFade;
                hitColor = min(texture(uScene, suv).rgb, vec3(8.0));
                break;
            }
        }
        oColor = vec4(hitColor * hitWeight, hitWeight);
    } else {
        // Depth-aware bilateral upsample of the premultiplied reflection.
        vec2 halfRes = uResolution * 0.5;
        vec2 coord = vUv * halfRes - 0.5;
        vec2 base = floor(coord);
        vec2 f = coord - base;
        float d0 = texture(uDepth, vUv).r;
        vec3 sum = vec3(0.0);
        float weightSum = 0.0;
        for (int y = 0; y <= 1; ++y) {
            for (int x = 0; x <= 1; ++x) {
                vec2 p = clamp(base + vec2(float(x), float(y)), vec2(0.0), halfRes - 1.0);
                vec2 uv = (p + 0.5) / halfRes;
                float d = texture(uDepth, uv).r;
                float depthWeight = 1.0 / (1.0 + abs(d - d0) * 400.0);
                float bilinear = (x == 0 ? 1.0 - f.x : f.x) * (y == 0 ? 1.0 - f.y : f.y);
                float w = depthWeight * bilinear;
                sum += texture(uReflection, uv).rgb * w;
                weightSum += w;
            }
        }
        vec3 reflection = weightSum > 1e-4 ? sum / weightSum : vec3(0.0);
        oColor = vec4(texture(uScene, vUv).rgb + reflection, 1.0);
    }
}