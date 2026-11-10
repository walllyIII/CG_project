#version 460 core
// Bloom prefilter: exposure-normalised linear HDR -> half-resolution thresholded radiance.
// The 13-tap COD/Jimenez downsample supplies a stable base for the pyramid; the soft-knee
// threshold is applied afterwards so a highlight has to out-shine diffuse white (1.0) to
// contribute. Dark water (scene radiance << 1 even after exposure) therefore never blooms:
// only lamp entries in frame and specular highlights seed the chain.
in vec2 vUv;
out vec4 fragColor;

uniform sampler2D uHdr;
uniform vec2 uTexelSize;       // 1 / full-resolution HDR size
uniform float uExposureScale;  // 2^EV * calibration constant (same exposure as the tonemap)
uniform float uThreshold;      // display-linear threshold, 1.0 == diffuse white
uniform float uSoftKnee;       // knee width as a fraction of the threshold
uniform float uMaxInput;       // clamp extreme specular fireflies (sensor saturation)

vec3 downsample13(vec2 uv, vec2 t) {
    vec3 a = texture(uHdr, uv + t * vec2(-2.0,  2.0)).rgb;
    vec3 b = texture(uHdr, uv + t * vec2( 0.0,  2.0)).rgb;
    vec3 c = texture(uHdr, uv + t * vec2( 2.0,  2.0)).rgb;
    vec3 d = texture(uHdr, uv + t * vec2(-2.0,  0.0)).rgb;
    vec3 e = texture(uHdr, uv).rgb;
    vec3 f = texture(uHdr, uv + t * vec2( 2.0,  0.0)).rgb;
    vec3 g = texture(uHdr, uv + t * vec2(-2.0, -2.0)).rgb;
    vec3 h = texture(uHdr, uv + t * vec2( 0.0, -2.0)).rgb;
    vec3 i = texture(uHdr, uv + t * vec2( 2.0, -2.0)).rgb;
    vec3 j = texture(uHdr, uv + t * vec2(-1.0,  1.0)).rgb;
    vec3 k = texture(uHdr, uv + t * vec2( 1.0,  1.0)).rgb;
    vec3 l = texture(uHdr, uv + t * vec2(-1.0, -1.0)).rgb;
    vec3 m = texture(uHdr, uv + t * vec2( 1.0, -1.0)).rgb;
    return e * 0.125
         + (a + c + g + i) * 0.03125
         + (b + d + f + h) * 0.0625
         + (j + k + l + m) * 0.125;
}

void main() {
    vec3 color = downsample13(vUv, uTexelSize) * uExposureScale;
    color = min(color, vec3(uMaxInput));

    float brightness = max(color.r, max(color.g, color.b));
    float knee = uThreshold * uSoftKnee;
    float soft = clamp(brightness - uThreshold + knee, 0.0, 2.0 * knee);
    soft = soft * soft / (4.0 * knee + 1e-5);
    float contribution = max(soft, brightness - uThreshold) / max(brightness, 1e-5);
    fragColor = vec4(color * contribution, 1.0);
}
