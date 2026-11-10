#version 460 core
// OSD / laser overlay vertex shader.
// Input positions are in pixels with a TOP-LEFT origin, matching the documentary
// overlay model: the CPU builds quads straight from stb_easy_font output (which is
// already 2D pixel space) plus the two laser glow quads. The orthographic transform
// and the Y flip to GL clip space happen here.

layout(location = 0) in vec2 aPosPx;   // pixels, top-left origin
layout(location = 1) in vec4 aColor;   // straight RGBA written into the final LDR target
layout(location = 2) in vec2 aUV;      // laser glow quads only

uniform vec2 uScreenSize;              // pixels (render target size)

out vec4 vColor;
out vec2 vUV;

void main() {
    vec2 safeSize = max(uScreenSize, vec2(1.0));
    vec2 ndc = vec2(aPosPx.x / safeSize.x * 2.0 - 1.0,
                    1.0 - aPosPx.y / safeSize.y * 2.0);
    gl_Position = vec4(ndc, 0.0, 1.0);
    vColor = aColor;
    vUV = aUV;
}
