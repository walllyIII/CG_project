#version 460 core
// Opaque surface vertex stage. Attribute contract is fixed by engine/mesh.hpp:
//   0 = position, 1 = normal, 2 = uv, 3 = wear (0 = intact, 1 = bare steel).
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;
layout(location = 3) in float aWear;

uniform mat4 uModel;
uniform mat4 uViewProj;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUv;
out float vWear;

void main() {
    vec4 world = uModel * vec4(aPosition, 1.0);
    vWorldPos = world.xyz;
    vNormal = mat3(uModel) * aNormal;   // scene models are rigid / uniformly scaled
    vUv = aUv;
    vWear = aWear;
    gl_Position = uViewProj * world;
}
