#version 460 core
// Instanced camera-facing marine snow. All animation happens here from uTime:
//   base position (static per instance) + drift + per-particle sinusoidal jitter,
//   wrapped seamlessly into a camera-centred cube (camera motion never drags snow).
// Per-instance attributes are static (uploaded once).
layout(location = 0) in vec4 aBasePosSize;   // xyz = base pos in [0,cube), w = diameter (m)
layout(location = 1) in vec4 aParams;        // x = seed, y = alpha, zw = unused

uniform mat4 uViewProj;
uniform vec3 uCameraPos;
uniform vec3 uCameraForward;
uniform vec3 uCameraRight;
uniform vec3 uCameraUp;
uniform float uTime;
uniform float uCubeSize;
uniform float uDriftSpeed;
uniform float uRadiansPerPixel;   // 2*tan(fovY/2)/height

uniform vec3 uSigmaT;
uniform vec3 uLightPos[2];
uniform vec3 uLightDir[2];
uniform vec3 uLightColor[2];
uniform float uLightCosInner[2];
uniform float uLightCosOuter[2];
uniform float uSpriteGain;
uniform float uSnowSizeScale;   // global size/alpha multiplier (look-dev)
uniform float uFadeStart;
uniform float uFadeEnd;

out vec3 vRadiance;
out float vAlpha;
out float vViewDepth;
out vec2 vLocal;

void main() {
    float seed = aParams.x;
    float ph = seed * 6.2831853;

    vec3 p = aBasePosSize.xyz;
    p.x += uTime * uDriftSpeed + 0.12 * sin(uTime * 0.31 + ph);
    p.y += 0.10 * sin(uTime * 0.47 + ph * 1.7);
    p.z += 0.13 * cos(uTime * 0.39 + ph * 2.3);

    // Seamless wrap into a cube of side uCubeSize centred on the camera.
    vec3 rel = p - uCameraPos;
    rel = mod(rel + 0.5 * uCubeSize, uCubeSize) - 0.5 * uCubeSize;
    vec3 center = uCameraPos + rel;

    vec3 viewVec = center - uCameraPos;
    float dist = max(length(viewVec), 1e-4);
    vec3 vdir = viewVec / dist;

    // Quad corner from gl_VertexID (triangle strip).
    vec2 corner = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1)) * 2.0 - 1.0;

    // Minimum on-screen size so sub-pixel flakes neither wink in and out nor get
    // discarded by the round-sprite test; dim them instead of letting them vanish.
    // Distant flakes are kept as small crisp specks rather than inflated blobs.
    float diameter = aBasePosSize.w * uSnowSizeScale;
    float pxSize = diameter / max(dist * uRadiansPerPixel, 1e-6);
    float minPx = mix(2.1, 1.55, smoothstep(5.0, 20.0, dist));
    float quadPx = max(pxSize, minPx);
    float inflate = pxSize / quadPx;
    float quadDiameter = quadPx * dist * uRadiansPerPixel;
    // Sub-pixel flakes are splatted to a minimum size and dimmed, but not below a
    // floor: a real marine-snow field stays readable as speckle at range.
    float alpha = aParams.y * mix(0.30, 1.0, inflate) * uSnowSizeScale;

    // Within 0.5 m: defocus - bigger quad, lower alpha.
    float nearBlend = clamp(1.0 - dist / 0.5, 0.0, 1.0);
    quadDiameter *= 1.0 + 2.5 * nearBlend;
    alpha *= 1.0 - 0.85 * nearBlend;

    // Far fade hides the cube-wrap pop.
    alpha *= 1.0 - smoothstep(uFadeStart, uFadeEnd, dist);

    // Spot lighting (cone + inverse square, shadow-free) evaluated per particle.
    vec3 irradiance = vec3(0.0);
    for (int i = 0; i < 2; ++i) {
        vec3 toLight = uLightPos[i] - center;
        float d = max(length(toLight), 1e-3);
        float cosCone = dot(uLightDir[i], -toLight / d);
        float spot = smoothstep(uLightCosOuter[i], uLightCosInner[i], cosCone);
        irradiance += uLightColor[i] * (spot / (d * d + 0.05));
    }
    vec3 transmittance = exp(-uSigmaT * dist);
    vRadiance = (0.8 / 3.14159265) * irradiance * uSpriteGain * transmittance;

    // Billboards face the camera plane (world-space right/up).
    vec3 world = center + (uCameraRight * corner.x + uCameraUp * corner.y) * (0.5 * quadDiameter);

    vAlpha = alpha;
    vViewDepth = dot(center - uCameraPos, uCameraForward);
    vLocal = corner;
    gl_Position = uViewProj * vec4(world, 1.0);
}
