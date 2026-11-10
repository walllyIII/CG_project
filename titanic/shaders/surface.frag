#version 460 core
// Opaque PBR surface: GGX Cook-Torrance, two ROV LED spot lights with 5-tap Poisson
// PCF shadows, per-channel water transmittance from surface to camera.
// PLACEHOLDER quality level; scene/surface agent refines maps + wear blending.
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

const float PI = 3.14159265359;
const vec2 kShadowTexel = vec2(1.0 / 2048.0);

float distributionGGX(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float d = NdotH * NdotH * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d + 1e-7);
}
float geometrySchlick(float NdotV, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return NdotV / (NdotV * (1.0 - k) + k);
}
float geometrySmith(vec3 N, vec3 V, vec3 L, float roughness) {
    return geometrySchlick(max(dot(N, V), 0.0), roughness) *
           geometrySchlick(max(dot(N, L), 0.0), roughness);
}
vec3 fresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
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
    float invmax = inversesqrt(max(dot(T, T), dot(B, B)) + 1e-8);
    return mat3(T * invmax, B * invmax, N);
}

float shadowLookup(sampler2D shadowMap, mat4 lightVP, vec3 worldPos, vec3 N, vec3 L) {
    // Normal offset + slope-scaled bias: avoids acne without visible peter-panning.
    vec3 offsetPos = worldPos + N * 0.05 + L * 0.02;
    vec4 clip = lightVP * vec4(offsetPos, 1.0);
    vec3 proj = clip.xyz / max(clip.w, 1e-4);
    proj = proj * 0.5 + 0.5;
    if (proj.z <= 0.0 || proj.z >= 1.0) return 1.0;
    if (proj.x < 0.0 || proj.x > 1.0 || proj.y < 0.0 || proj.y > 1.0) return 1.0;
    float bias = max(0.0025 * (1.0 - dot(N, L)), 0.0006);
    const vec2 poisson[5] = vec2[5](
        vec2(0.0, 0.0), vec2(0.82, 0.31), vec2(-0.71, 0.52),
        vec2(0.21, -0.91), vec2(-0.43, -0.62));
    float sum = 0.0;
    for (int i = 0; i < 5; ++i) {
        float d = texture(shadowMap, proj.xy + poisson[i] * kShadowTexel * 1.7).r;
        sum += (proj.z - bias) > d ? 0.0 : 1.0;
    }
    return sum / 5.0;
}

void main() {
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCameraPos - vWorldPos);
    float viewDist = length(uCameraPos - vWorldPos);

    // --- material sampling -------------------------------------------------
    vec3 albedo;
    vec3 normalMap;
    vec2 uv = vUv * uTiling;
    if (uTriplanar != 0) {
        vec3 w = pow(abs(N), vec3(4.0));
        w /= (w.x + w.y + w.z);
        vec3 p = vWorldPos * uTiling.x;
        vec3 aX = texture(uAlbedoTex, p.zy).rgb;
        vec3 aY = texture(uAlbedoTex, p.xz).rgb;
        vec3 aZ = texture(uAlbedoTex, p.xy).rgb;
        albedo = (aX * w.x + aY * w.y + aZ * w.z) * uAlbedo;
        normalMap = vec3(0.0, 0.0, 1.0);
    } else {
        albedo = texture(uAlbedoTex, uv).rgb * uAlbedo;
        normalMap = texture(uNormalTex, uv).xyz * 2.0 - 1.0;
        normalMap.xy *= uNormalStrength;
        mat3 TBN = cotangentFrame(N, vWorldPos, uv);
        N = normalize(TBN * normalize(normalMap));
    }

    float roughness = uRoughness;
    float metallic = uMetallic;
    if (uUseWear > 0.0) {
        // Corroded paint gives way to bare steel where the hull is damaged.
        float wear = clamp(vWear * uUseWear, 0.0, 1.0);
        albedo = mix(albedo, texture(uAlbedoTex, uv * 1.3 + 0.37).rgb * uAlbedoWorn, wear);
        roughness = mix(roughness, uRoughnessWorn, wear);
        metallic = mix(metallic, uMetallicWorn, wear);
    }

    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    vec3 Lo = vec3(0.0);

    for (int i = 0; i < 2; ++i) {
        vec3 L = uLightPos[i] - vWorldPos;
        float dist = length(L);
        L /= max(dist, 1e-4);
        float cosAngle = dot(-L, normalize(uLightDir[i]));
        float spot = smoothstep(uLightCosOuter[i], uLightCosInner[i], cosAngle);
        if (spot <= 0.0) continue;
        float attenuation = 1.0 / (dist * dist + 0.05);
        vec3 radiance = uLightColor[i] * spot * attenuation;
        float visibility = 1.0;
        if (uShadowsOn != 0) {
            visibility = (i == 0) ? shadowLookup(uShadowMap0, uLightViewProj[0], vWorldPos, N, L)
                                  : shadowLookup(uShadowMap1, uLightViewProj[1], vWorldPos, N, L);
        }
        radiance *= visibility;

        vec3 H = normalize(V + L);
        float NdotL = max(dot(N, L), 0.0);
        float NdotV = max(dot(N, V), 0.0);
        float D = distributionGGX(N, H, roughness);
        float G = geometrySmith(N, V, L, roughness);
        vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);
        vec3 specular = (D * G * F) / (4.0 * NdotV * NdotL + 1e-4);
        vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
        Lo += (kD * albedo / PI + specular) * radiance * NdotL;
    }

    Lo += uAmbient * albedo;

    // Water column extinction between the surface and the ROV camera.
    vec3 transmittance = exp(-uSigmaT * viewDist);
    vec3 color = Lo * transmittance;

    fragColor = vec4(color, 1.0);
}
