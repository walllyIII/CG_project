#version 460 core
// Bloom upsample: 9-tap tent filter. The result is ADDED onto the next larger mip
// (GL_ONE, GL_ONE) so the pyramid accumulates into a soft halo around bright pixels.
in vec2 vUv;
out vec4 fragColor;

uniform sampler2D uSource;
uniform vec2 uTexelSize;   // 1 / source (smaller mip) size
uniform float uWeight;

vec3 tent9(vec2 uv, vec2 t) {
    vec3 result = texture(uSource, uv).rgb * 4.0;
    result += texture(uSource, uv + vec2(-t.x, 0.0)).rgb * 2.0;
    result += texture(uSource, uv + vec2( t.x, 0.0)).rgb * 2.0;
    result += texture(uSource, uv + vec2(0.0, -t.y)).rgb * 2.0;
    result += texture(uSource, uv + vec2(0.0,  t.y)).rgb * 2.0;
    result += texture(uSource, uv + vec2(-t.x, -t.y)).rgb;
    result += texture(uSource, uv + vec2( t.x, -t.y)).rgb;
    result += texture(uSource, uv + vec2(-t.x,  t.y)).rgb;
    result += texture(uSource, uv + vec2( t.x,  t.y)).rgb;
    return result * (1.0 / 16.0);
}

void main() {
    fragColor = vec4(tent9(vUv, uTexelSize) * uWeight, 1.0);
}
