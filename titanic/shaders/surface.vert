#version 460 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;
layout(location = 3) in float aWear;
layout(location = 4) in float aKind;

uniform mat4 uModel;
uniform mat4 uViewProj;      // jittered for the temporal filter

// Sediment deformation heightfield (v2 5.6 / 9.4): the seabed chunks displace their
// vertices by the brushed crater depth, and the normal is tilted to match the wall.
uniform sampler2D uDeformTex;
uniform vec4 uDeformRect;    // xy = world-space min (x,z), zw = world size
uniform int uDeformOn;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUv;
out float vWear;
flat out float vKind;

void main() {
    vec4 world = uModel * vec4(aPosition, 1.0);
    vec3 normal = mat3(uModel) * aNormal;   // models are rigid (no non-uniform scale)
    if (uDeformOn == 1 && aKind > 8.5 && aKind < 9.5) {
        vec2 uv = (world.xz - uDeformRect.xy) / uDeformRect.zw;
        float depth = texture(uDeformTex, uv).r;
        float texel = uDeformRect.z / 1024.0;
        float ex = (texture(uDeformTex, uv + vec2(texel, 0.0)).r -
                    texture(uDeformTex, uv - vec2(texel, 0.0)).r) / texel;
        float ez = (texture(uDeformTex, uv + vec2(0.0, texel)).r -
                    texture(uDeformTex, uv - vec2(0.0, texel)).r) / texel;
        world.y -= depth;
        normal = normalize(normal + vec3(ex, 0.0, ez) * 0.9);
    }
    vWorldPos = world.xyz;
    vNormal = normal;
    vUv = aUv;
    vWear = aWear;
    vKind = aKind;
    gl_Position = uViewProj * world;
}
