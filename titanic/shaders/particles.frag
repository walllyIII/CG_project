#version 460 core
// particles.frag - soft round billboard with a premultiplied-alpha result.
// The colour is already alpha-weighted by the vertex shader; here the sprite
// profile shapes both the added light and the opacity (so a dense cloud hides
// what is behind it, while a sparse flake is almost purely additive).
in vec3 vColor;
in vec2 vLocal;
in float vSoft;
in float vAlpha;
layout(location = 0) out vec4 oColor;

void main() {
    float d2 = dot(vLocal, vLocal);
    if (d2 >= 1.0) discard;
    float d = sqrt(d2);
    float disc = 1.0 - smoothstep(0.55, 1.0, d);
    float core = 1.0 - d2;
    float profile = mix(core * core, disc, vSoft);
    oColor = vec4(vColor * profile, vAlpha * profile);
}
