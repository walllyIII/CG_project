#version 460 core
invariant gl_Position;
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;
layout(location = 3) in float aWear;
layout(location = 4) in float aKind;

uniform mat4 uModel;
uniform float uWaterTime;
uniform mat4 uViewProj;      // jittered for the temporal filter

// Sediment deformation heightfield (v2 5.6 / 9.4): the seabed chunks displace their
// vertices by the brushed crater depth, and the normal is tilted to match the wall.
uniform sampler2D uDeformTex;
uniform vec4 uDeformRect;    // xy = world-space min (x,z), zw = world size
uniform int uDeformOn;

out vec3 vWorldPos;
out vec3 vRestPos;
out vec3 vNormal;
out vec2 vUv;
out float vWear;
flat out float vKind;

void main() {
    vec3 local = aPosition, nlocal = aNormal;
    if(aKind==7.) {
        // A travelling body wave with amplitude growing towards the caudal fin.
        // Per-individual speed and phase come from the constant body scale.
        float size=length(uModel[0].xyz);
        float t=max(0.,.34-local.z);
        float angle=local.z*7.8+uWaterTime*(11.9-3.4*size)+size*62.;
        float dXdz=.125*(7.8*t*t*cos(angle)-2.*t*sin(angle));
        local.x+=.125*t*t*sin(angle);
        nlocal.z-=dXdz*nlocal.x;
    }
    vec4 world = uModel * vec4(local, 1.0);
    // Compressed silt and telescoping cylinders have nonuniform scale.
    bool stretched=aKind==13. || aKind==10. || aKind==11.;
    vec3 normal = stretched ? transpose(inverse(mat3(uModel))) * nlocal
                              : mat3(uModel) * nlocal;
    // talus::loose is added to the material index on loose fragments.
    // Follow the brushed depth but retain the shard's hard face normal.
    bool loose = aKind >= 32.;
    if (uDeformOn == 1 && loose) {
        world.y -= texture(uDeformTex, (world.xz - uDeformRect.xy) / uDeformRect.zw).r;
    } else if (uDeformOn == 1 && aKind > 8.5 && aKind < 9.5) {
        vec2 uv = (world.xz - uDeformRect.xy) / uDeformRect.zw;
        float depth = texture(uDeformTex, uv).r;
        vec2 texel = 1.0 / vec2(textureSize(uDeformTex, 0));
        vec2 span = 2.0 * texel * uDeformRect.zw;
        float ex = (textureOffset(uDeformTex, uv, ivec2(1, 0)).r -
                    textureOffset(uDeformTex, uv, ivec2(-1, 0)).r) / span.x;
        float ez = (textureOffset(uDeformTex, uv, ivec2(0, 1)).r -
                    textureOffset(uDeformTex, uv, ivec2(0, -1)).r) / span.y;
        world.y -= depth;
        normal = normalize(normal + vec3(ex, 0.0, ez) * 0.9);
    }
    vWorldPos = world.xyz;
    vRestPos = aPosition;
    vNormal = normal;
    vUv = aUv;
    vWear = aWear;
    vKind = loose ? aKind - 32. : aKind;
    gl_Position = uViewProj * world;
}
