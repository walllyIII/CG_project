#version 460 core
in float vLinearDepth;

uniform float uLightFar;

// The shadow maps store LINEAR depth (z / far): biases, blocker distances and
// penumbra sizes are then all plain metres in the lookup code.
void main() {
    gl_FragDepth = clamp(vLinearDepth / uLightFar, 0.0, 1.0);
}
