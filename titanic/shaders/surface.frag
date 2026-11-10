#version 460 core
// Opaque PBR surface for every lit object in the teaser.
//
//  * GGX Cook-Torrance: Trowbridge-Reitz D, height-correlated Smith visibility,
//    Schlick Fresnel.  Two analytic ROV LED spot lights (cone smoothstep,
//    inverse-square falloff) with 5-tap Poisson PCF shadows.
//  * Normal mapping from a derivative cotangent frame (UV materials) and a
//    whiteout-blended triplanar normal (sediment), so no tangents are needed.
//  * wear attribute blends corroded steel towards bare metal; a procedural flake
//    mask in the normal map's alpha adds chipped spots.
//  * Per-channel water transmittance exp(-uSigmaT * d) applied last, in linear
//    space.  No fake blue tint: extinction alone reddens->blue shifts with range.
//  * uAmbient stays 0 (the teaser has no IBL / ambient by design).
//
// Uniform names/meaning are fixed by engine/renderer.cpp - do not rename.
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUv;
in float vWear;
out vec4 fragColor;

uniform vec3 uCameraPos;

uniform vec3 uLightPos[2];
uniform vec3 uLightDir[2];
uniform vec3 uLightColor[2];
uniform float uLightCosInner[2];
uniform float uLightCosOuter[2];
uniform float uLightRange[2];
uniform mat4 uLightViewProj[2];
uniform sampler2D uShadowMap0;
uniform sampler2D uShadowMap1;
uniform int uShadowsOn;
uniform vec3 uSigmaT;

uniform vec3 uAlbedo;
uniform float uRoughness;
uniform float uMetallic;
uniform vec3 uAlbedoWorn;
uniform float uRoughnessWorn;
uniform float uMetallicWorn;
uniform float uUseWear;
uniform sampler2D uAlbedoTex;
uniform sampler2D uNormalTex;
uniform float uNormalStrength;
uniform vec2 uTiling;
uniform int uTriplanar;
uniform float uAmbient;

const float PI = 3.141592653589793;
const float kAlbedoDecode = 2.0;          // albedoTex.rgb = 0.5 * modulation (mean 1.0)
const float kShadowTexel = 1.0 / 2048.0;  // shadow maps are 2048^2

float saturate1(float x) { return clamp(x, 0.0, 1.0); }

// --- specular BRDF ---------------------------------------------------------
float D_GGX(float NdotH, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float d = NdotH * NdotH * (a2 - 1.0) + 1.0;
    return a2 / max(PI * d * d, 1e-7);
}

// Height-correlated Smith joint masking-shadowing, already divided by 4 NdotV NdotL.
float V_SmithGGXCorrelated(float NdotV, float NdotL, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float gv = NdotL * sqrt(NdotV * NdotV * (1.0 - a2) + a2);
    float gl = NdotV * sqrt(NdotL * NdotL * (1.0 - a2) + a2);
    return 0.5 / max(gv + gl, 1e-5);
}

vec3 F_Schlick(float cosTheta, vec3 F0) {
    float f = pow(1.0 - saturate1(cosTheta), 5.0);
    return F0 + (1.0 - F0) * f;
}

mat3 cotangentFrame(vec3 N, vec3 p, vec2 uv) {
    vec3 dp1 = dFdx(p);
    vec3 dp2 = dFdy(p);
    vec2 duv1 = dFdx(uv);
    vec2 duv2 = dFdy(uv);
    vec3 dp2perp = cross(dp2, N);
    vec3 dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float invmax = inversesqrt(max(max(dot(T, T), dot(B, B)), 1e-8));
    return mat3(T * invmax, B * invmax, N);
}

// --- spot shadows ----------------------------------------------------------
// 5-tap Poisson PCF with a world-space depth bias and a normal offset, both
// scaled by the shadow-map texel footprint at the fragment's range, so there is
// no acne up close and no detached ("floating") contact shadow far away.
//
// The stored window depth is converted back to metres along the light axis. The
// spot projection maps view depth d to ndc = A + m32/d; A and m32 are recovered
// from two probe points on the light axis using the light's own view-projection
// uniform, so this stays valid if the renderer changes its near/far planes.
float shadowVisibility(sampler2D shadowMap, mat4 lightVP, int lightIndex,
                       vec3 lightPos, vec3 lightDir, vec3 Ngeo, vec3 worldPos, float NdotL) {
    vec4 probe1 = lightVP * vec4(lightPos + lightDir * 1.0, 1.0);
    vec4 probe2 = lightVP * vec4(lightPos + lightDir * 2.0, 1.0);
    float n1 = probe1.z / max(probe1.w, 1e-5);
    float n2 = probe2.z / max(probe2.w, 1e-5);
    float m32 = 2.0 * (n1 - n2);          // ndc = A + m32 / dist
    float axisA = n1 - m32;

    float cosOuter = clamp(uLightCosOuter[lightIndex], 0.2, 0.9999);
    float tanOuter = sqrt(1.0 - cosOuter * cosOuter) / cosOuter;

    // normal offset: lift the comparison point off the surface by ~2.5 shadow
    // texels (texelWorld grows with range, so the offset stays proportional).
    float distToLight = dot(worldPos - lightPos, lightDir);
    if (distToLight <= 0.0) return 1.0;
    float texelWorld = 2.0 * tanOuter * max(distToLight, 0.05) * kShadowTexel * 1.02;
    vec3 probePos = worldPos + Ngeo * (texelWorld * 2.5);

    vec4 clip = lightVP * vec4(probePos, 1.0);
    float fragDist = clip.w;                       // == distance along the spot axis
    if (fragDist <= 1e-4) return 1.0;
    vec2 uv = clip.xy / fragDist * 0.5 + 0.5;
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) return 1.0;

    // slope-scaled depth bias (world metres): grows as the surface turns away
    // from the light, where the depth derivative across a shadow texel explodes.
    float bias = texelWorld * (1.0 + 4.0 * (1.0 - NdotL)) + 0.002;
    float compare = fragDist - bias;

    const vec2 poisson[5] = vec2[5](
        vec2(0.0, 0.0), vec2(0.86, 0.21), vec2(-0.64, 0.62),
        vec2(0.13, -0.92), vec2(-0.73, -0.55));

    float visible = 0.0;
    for (int t = 0; t < 5; ++t) {
        float depth = texture(shadowMap, uv + poisson[t] * (kShadowTexel * 1.7)).r;
        float denom = (depth * 2.0 - 1.0) - axisA;
        float storedDist = abs(denom) > 1e-6 ? m32 / denom : 1e6;
        visible += (compare > storedDist) ? 0.0 : 1.0;
    }
    return visible * 0.2;
}

void main() {
    vec3 Ngeo = normalize(vNormal);
    vec3 toCamera = uCameraPos - vWorldPos;
    float viewDist = length(toCamera);
    vec3 V = toCamera / max(viewDist, 1e-5);

    // --- material sampling --------------------------------------------------
    vec3 N = Ngeo;
    vec3 albedo;
    float roughMask = 0.5;
    vec4 normalSample = vec4(0.5, 0.5, 1.0, 0.0);
    vec2 uv = vUv * uTiling;

    if (uTriplanar != 0) {
        // Sediment: world-space triplanar albedo + normal, two albedo scales so
        // the 4 m tile never reads as a tile. World UVs are metres (debug only).
        vec3 blend = pow(abs(Ngeo), vec3(4.0));
        blend /= max(blend.x + blend.y + blend.z, 1e-5);
        vec3 p = vWorldPos * uTiling.x;
        vec3 pf = p * 3.0 + vec3(0.37, 0.11, 0.73);

        vec4 aX = texture(uAlbedoTex, p.zy);
        vec4 aY = texture(uAlbedoTex, p.xz);
        vec4 aZ = texture(uAlbedoTex, p.xy);
        vec4 fX = texture(uAlbedoTex, pf.zy);
        vec4 fY = texture(uAlbedoTex, pf.xz);
        vec4 fZ = texture(uAlbedoTex, pf.xy);
        vec3 aBase = aX.rgb * blend.x + aY.rgb * blend.y + aZ.rgb * blend.z;
        vec3 aFine = fX.rgb * blend.x + fY.rgb * blend.y + fZ.rgb * blend.z;
        albedo = uAlbedo * (aBase * kAlbedoDecode) * (0.55 + 0.45 * aFine * kAlbedoDecode);
        roughMask = aX.a * blend.x + aY.a * blend.y + aZ.a * blend.z;

        vec3 tX = texture(uNormalTex, p.zy).xyz * 2.0 - 1.0;
        vec3 tY = texture(uNormalTex, p.xz).xyz * 2.0 - 1.0;
        vec3 tZ = texture(uNormalTex, p.xy).xyz * 2.0 - 1.0;
        // whiteout blend: fold the geometric normal into each tangent frame
        tX = vec3(tX.xy + Ngeo.zy, abs(tX.z) * Ngeo.x);
        tY = vec3(tY.xy + Ngeo.xz, abs(tY.z) * Ngeo.y);
        tZ = vec3(tZ.xy + Ngeo.xy, abs(tZ.z) * Ngeo.z);
        vec3 worldN = tX.zyx * blend.x + tY.xzy * blend.y + tZ.xyz * blend.z;
        N = normalize(mix(Ngeo, normalize(worldN), uNormalStrength));
    } else {
        vec4 base = texture(uAlbedoTex, uv);
        normalSample = texture(uNormalTex, uv);
        // second, much coarser sample of the same map breaks up the tiling
        vec3 macro = texture(uAlbedoTex, uv * 0.19 + vec2(0.613, 0.271)).rgb * kAlbedoDecode;
        albedo = uAlbedo * (base.rgb * kAlbedoDecode) * (0.72 + 0.28 * macro);
        roughMask = base.a;

        vec3 tanN = normalSample.xyz * 2.0 - 1.0;
        tanN.xy *= uNormalStrength;
        mat3 TBN = cotangentFrame(Ngeo, vWorldPos, uv);
        N = normalize(TBN * normalize(tanN));
    }

    // --- wear: rusted paint gives way to bare steel -------------------------
    float roughness = uRoughness * (0.78 + 0.44 * roughMask);
    float metallic = uMetallic;
    if (uUseWear > 0.0) {
        float flake = normalSample.a;                  // procedural chipped-away mask
        float wear = saturate1(vWear * uUseWear + flake * 0.38);
        vec4 wornSample = texture(uAlbedoTex, uv * 1.37 + vec2(0.31, 0.67));
        vec3 wornAlbedo = uAlbedoWorn * mix(vec3(1.0), wornSample.rgb * kAlbedoDecode, 0.45);
        albedo = mix(albedo, wornAlbedo, wear);
        roughness = mix(roughness, uRoughnessWorn, wear);
        metallic = mix(metallic, uMetallicWorn, wear);
    }
    roughness = clamp(roughness, 0.03, 1.0);
    vec3 F0 = mix(vec3(0.04), albedo, metallic);

    // --- two ROV LED spot lights -------------------------------------------
    vec3 Lo = vec3(0.0);
    for (int i = 0; i < 2; ++i) {
        vec3 toLight = uLightPos[i] - vWorldPos;
        float dist2 = dot(toLight, toLight);
        float dist = sqrt(dist2);
        vec3 L = toLight / max(dist, 1e-4);

        float cosAngle = dot(-L, normalize(uLightDir[i]));
        float spot = smoothstep(uLightCosOuter[i], uLightCosInner[i], cosAngle);
        if (spot <= 0.0) continue;
        float NdotL = max(dot(N, L), 0.0);
        if (NdotL <= 0.0) continue;
        float NdotV = max(dot(N, V), 1e-4);

        vec3 radiance = uLightColor[i] * (spot / max(dist2, 0.01));  // inverse-square
        if (uShadowsOn != 0) {
            if (i == 0) {
                radiance *= shadowVisibility(uShadowMap0, uLightViewProj[0], 0,
                                             uLightPos[0], normalize(uLightDir[0]), Ngeo, vWorldPos, NdotL);
            } else {
                radiance *= shadowVisibility(uShadowMap1, uLightViewProj[1], 1,
                                             uLightPos[1], normalize(uLightDir[1]), Ngeo, vWorldPos, NdotL);
            }
        }

        vec3 H = normalize(V + L);
        float NdotH = saturate1(dot(N, H));
        float VdotH = saturate1(dot(V, H));
        float D = D_GGX(NdotH, roughness);
        float Vis = V_SmithGGXCorrelated(NdotV, NdotL, roughness);
        vec3 F = F_Schlick(VdotH, F0);
        vec3 specular = D * Vis * F;
        vec3 diffuse = (1.0 - F) * (1.0 - metallic) * albedo * (1.0 / PI);
        Lo += (diffuse + specular) * radiance * NdotL;
    }

    Lo += uAmbient * albedo;   // uAmbient == 0 by design

    vec3 transmittance = exp(-uSigmaT * viewDist);
    fragColor = vec4(Lo * transmittance, 1.0);
}
