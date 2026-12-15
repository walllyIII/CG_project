#version 460 core
layout(location = 0) in vec3 aPosition;

uniform mat4 uModel;
uniform mat4 uLightViewProj;

out float vLinearDepth;   // metres along the light axis

void main() {
    gl_Position = uLightViewProj * (uModel * vec4(aPosition, 1.0));
    vLinearDepth = gl_Position.w;
}
