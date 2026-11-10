#version 460 core
// Bloom downsample: 13-tap COD/Jimenez filter (weights sum to 1), half-res per level.
in vec2 vUv;
out vec4 fragColor;

uniform sampler2D uSource;
uniform vec2 uTexelSize;   // 1 / source size

vec3 downsample13(vec2 uv, vec2 t) {
    vec3 a = texture(uSource, uv + t * vec2(-2.0,  2.0)).rgb;
    vec3 b = texture(uSource, uv + t * vec2( 0.0,  2.0)).rgb;
    vec3 c = texture(uSource, uv + t * vec2( 2.0,  2.0)).rgb;
    vec3 d = texture(uSource, uv + t * vec2(-2.0,  0.0)).rgb;
    vec3 e = texture(uSource, uv).rgb;
    vec3 f = texture(uSource, uv + t * vec2( 2.0,  0.0)).rgb;
    vec3 g = texture(uSource, uv + t * vec2(-2.0, -2.0)).rgb;
    vec3 h = texture(uSource, uv + t * vec2( 0.0, -2.0)).rgb;
    vec3 i = texture(uSource, uv + t * vec2( 2.0, -2.0)).rgb;
    vec3 j = texture(uSource, uv + t * vec2(-1.0,  1.0)).rgb;
    vec3 k = texture(uSource, uv + t * vec2( 1.0,  1.0)).rgb;
    vec3 l = texture(uSource, uv + t * vec2(-1.0, -1.0)).rgb;
    vec3 m = texture(uSource, uv + t * vec2( 1.0, -1.0)).rgb;
    return e * 0.125
         + (a + c + g + i) * 0.03125
         + (b + d + f + h) * 0.0625
         + (j + k + l + m) * 0.125;
}

void main() {
    fragColor = vec4(downsample13(vUv, uTexelSize), 1.0);
}
