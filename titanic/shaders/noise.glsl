// =============================================================================
// noise.glsl - sine-free hashes and value noise for the procedural materials
// =============================================================================
#ifndef NOISE_GLSL
#define NOISE_GLSL

float hash11(float p) {
    p = fract(p * 0.1031);
    p *= p + 33.33;
    p *= p + p;
    return fract(p);
}

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float hash13(vec3 p3) {
    p3 = fract(p3 * 0.1031);
    p3 += dot(p3, p3.zyx + 31.32);
    return fract((p3.x + p3.y) * p3.z);
}

// Surface-only lattice. textureLod keeps the smooth curve even inside
// material branches and preserves the existing per-octave distance fades.
#ifdef MATERIAL_LATTICE
uniform sampler2D uNoisePlane;
uniform sampler3D uNoiseVolume;
float vnoise2(vec2 p) {
    vec2 f=fract(p);
    vec2 q=floor(p)+f*f*(3.-2.*f)+.5;
    return textureLod(uNoisePlane, q/vec2(textureSize(uNoisePlane,0)), 0.).x;
}
float vnoise3(vec3 p) {
    vec3 f=fract(p);
    vec3 q=floor(p)+f*f*(3.-2.*f)+.5;
    return textureLod(uNoiseVolume, q/vec3(textureSize(uNoiseVolume,0)), 0.).x;
}
#else
// 2D value noise, 0..1
float vnoise2(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash12(i);
    float b = hash12(i + vec2(1.0, 0.0));
    float c = hash12(i + vec2(0.0, 1.0));
    float d = hash12(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

// 3D value noise, 0..1
float vnoise3(vec3 p) {
    vec3 i = floor(p);
    vec3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float n000 = hash13(i);
    float n100 = hash13(i + vec3(1.0, 0.0, 0.0));
    float n010 = hash13(i + vec3(0.0, 1.0, 0.0));
    float n110 = hash13(i + vec3(1.0, 1.0, 0.0));
    float n001 = hash13(i + vec3(0.0, 0.0, 1.0));
    float n101 = hash13(i + vec3(1.0, 0.0, 1.0));
    float n011 = hash13(i + vec3(0.0, 1.0, 1.0));
    float n111 = hash13(i + vec3(1.0, 1.0, 1.0));
    return mix(mix(mix(n000, n100, f.x), mix(n010, n110, f.x), f.y),
               mix(mix(n001, n101, f.x), mix(n011, n111, f.x), f.y), f.z);
}

#endif

// Fractal sums, 0..1 (mean 0.5)
float fbm2(vec2 p, int octaves) {
    float sum = 0.0, amp = 0.5, norm = 0.0;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * vnoise2(p);
        norm += amp;
        p = p * 2.03 + vec2(17.3, 9.1);
        amp *= 0.5;
    }
    return sum / norm;
}

float fbm3(vec3 p, int octaves) {
    float sum = 0.0, amp = 0.5, norm = 0.0;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * vnoise3(p);
        norm += amp;
        p = p * 2.03 + vec3(17.3, 9.1, 4.7);
        amp *= 0.5;
    }
    return sum / norm;
}

#endif
