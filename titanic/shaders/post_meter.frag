#version 460 core
// Exposure meter. Reads the coarsest pyramid level and reduces it to ONE number in
// a 1x1 float target: a centre-weighted power mean of the scene luminance.
// A power mean (p ~ 2.5) leans toward the lit subject instead of the black water
// around it - the same thing a video engineer does when riding the iris on a
// floodlit wreck. The value then eases toward the measurement in log space,
// fast when the scene gets brighter (protect highlights), slower when it darkens.
in vec2 vUv;
layout(location = 0) out vec4 oColor;

uniform sampler2D uSmall;
uniform sampler2D uPrevious;
uniform float uDt;
uniform float uSnap;      // 1 = jump straight to the measurement (camera cut / stills)
uniform float uPower;

void main() {
    float sum = 0.0;
    float weightSum = 0.0;
    for (int y = 0; y < 12; ++y) {
        for (int x = 0; x < 18; ++x) {
            vec2 uv = (vec2(float(x), float(y)) + 0.5) / vec2(18.0, 12.0);
            vec3 c = textureLod(uSmall, uv, 0.0).rgb;
            float lum = max(dot(c, vec3(0.2126, 0.7152, 0.0722)), 0.0);
            vec2 q = uv - 0.5;
            float w = exp(-dot(q, q) * 4.5);
            sum += w * pow(lum, uPower);
            weightSum += w;
        }
    }
    float measured = pow(max(sum / weightSum, 1e-30), 1.0 / uPower);
    if (isnan(measured) || isinf(measured)) measured = 0.0;
    measured = max(measured, 1e-7);

    float previous = texelFetch(uPrevious, ivec2(0), 0).r;
    float value = measured;
    if (uSnap < 0.5 && previous > 0.0 && !isnan(previous) && !isinf(previous)) {
        float tau = measured > previous ? 0.30 : 0.85;
        float blend = 1.0 - exp(-uDt / tau);
        value = exp(mix(log(previous), log(measured), blend));
    }
    oColor = vec4(value, value, value, 1.0);
}
