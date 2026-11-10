#version 460 core
// OSD / laser overlay fragment shader.
//   uUseTexture == 0 -> flat colour quads (stb_easy_font bitmap strokes)
//   uUseTexture == 1 -> red laser spots; the glow texture supplies the alpha profile
//                       and the output is premultiplied for ONE / ONE_MINUS_SRC_ALPHA.

in vec4 vColor;
in vec2 vUV;

uniform int uUseTexture;
uniform sampler2D uGlow;

out vec4 fragColor;

void main() {
    if (uUseTexture != 0) {
        float alpha = vColor.a * texture(uGlow, vUV).a;
        fragColor = vec4(vColor.rgb * alpha, alpha);
    } else {
        fragColor = vColor;
    }
}
