#version 460 core
// Deferred decal box proxy (see engine/decals.hpp). One instanced unit cube per decal;
// the world-space box is built on the CPU from the decal position/orientation/halfSize.
layout(location = 0) in vec3 aCube;

uniform mat4 uViewProj;

struct GpuDecal {
    mat4 model;       // unit cube -> world-space decal box
    mat4 invModel;    // world -> box local space
    vec4 tintType;    // rgb = albedo ratio, w = decal type
    vec4 params;      // xy = half size (m), z = depth (m), w = opacity
    vec4 extra;       // x = seed
};
layout(std430, binding = 0) readonly buffer DecalBuffer { GpuDecal uDecals[]; };

out vec3 vWorldPos;
flat out int vDecalIndex;

void main() {
    // gl_InstanceID, not gl_InstanceIndex: NVIDIA's GLSL compiler gates the latter behind
    // GL_KHR_vulkan_glsl even in #version 460 core.
    GpuDecal d = uDecals[gl_InstanceID];
    vec4 world = d.model * vec4(aCube, 1.0);
    vWorldPos = world.xyz;
    vDecalIndex = gl_InstanceID;
    gl_Position = uViewProj * world;
}
