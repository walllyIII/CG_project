#version 460 core
// =============================================================================
// taa.frag - temporal anti-aliasing / temporal integration.
// The projection is jittered with a Halton sequence every frame. This pass
// reprojects the accumulated history through last frame's camera, rejects stale
// history with variance clipping in YCoCg, and blends in ~8 % of the new frame.
// It is what turns 1-px rails, rusticle strands, stochastic soft shadows and the
// dithered volumetrics into a clean, film-like image.
//   uMode 0: pass-through (TAA off / history reset)
//   uMode 1: realtime
//   uMode 2: still capture - exact running average of uSampleIndex + 1 frames
// =============================================================================
in vec2 vUv;
layout(location = 0) out vec4 oHistory;
layout(location = 1) out vec4 oColor;

uniform sampler2D uCurrent;
uniform sampler2D uHistory;
uniform sampler2D uDepth;
uniform mat4 uInvViewProj;        // current, jittered (matches the depth buffer)
uniform mat4 uViewProjNoJitter;   // current, unjittered
uniform mat4 uPrevViewProj;       // previous frame, unjittered
uniform vec2 uTexel;
uniform int uMode;
uniform bool uStationary;
uniform int uSampleIndex;

vec3 toYCoCg(vec3 c) {
    return vec3(0.25 * c.r + 0.5 * c.g + 0.25 * c.b, 0.5 * c.r - 0.5 * c.b, -0.25 * c.r + 0.5 * c.g - 0.25 * c.b);
}
vec3 fromYCoCg(vec3 c) {
    return vec3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z);
}

vec3 sanitize(vec3 c) {
    if (any(isnan(c)) || any(isinf(c))) return vec3(0.0);
    return clamp(c, vec3(0.0), vec3(4000.0));
}

// 9-tap Catmull-Rom (5 bilinear fetches would do; 9 keeps it exact) - sharper
// history under motion than plain bilinear.
vec3 sampleHistory(vec2 uv) {
    vec2 size = vec2(textureSize(uHistory, 0));
    vec2 pos = uv * size;
    vec2 centre = floor(pos - 0.5) + 0.5;
    vec2 f = pos - centre;
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    vec2 w3 = f * f * (-0.5 + 0.5 * f);
    vec2 w12 = w1 + w2;
    vec2 t0 = (centre - 1.0) / size;
    vec2 t3 = (centre + 2.0) / size;
    vec2 t12 = (centre + w2 / w12) / size;
    vec3 r = vec3(0.0);
    r += textureLod(uHistory, vec2(t0.x, t0.y), 0.0).rgb * (w0.x * w0.y);
    r += textureLod(uHistory, vec2(t12.x, t0.y), 0.0).rgb * (w12.x * w0.y);
    r += textureLod(uHistory, vec2(t3.x, t0.y), 0.0).rgb * (w3.x * w0.y);
    r += textureLod(uHistory, vec2(t0.x, t12.y), 0.0).rgb * (w0.x * w12.y);
    r += textureLod(uHistory, vec2(t12.x, t12.y), 0.0).rgb * (w12.x * w12.y);
    r += textureLod(uHistory, vec2(t3.x, t12.y), 0.0).rgb * (w3.x * w12.y);
    r += textureLod(uHistory, vec2(t0.x, t3.y), 0.0).rgb * (w0.x * w3.y);
    r += textureLod(uHistory, vec2(t12.x, t3.y), 0.0).rgb * (w12.x * w3.y);
    r += textureLod(uHistory, vec2(t3.x, t3.y), 0.0).rgb * (w3.x * w3.y);
    return max(r, vec3(0.0));
}

void main() {
    vec3 current = sanitize(texture(uCurrent, vUv).rgb);
    if (uMode == 0) {
        oHistory = vec4(current, 1.0);
        oColor = oHistory;
        return;
    }
    if (uMode == 2) {
        vec3 mean = sanitize(texelFetch(uHistory, ivec2(gl_FragCoord.xy), 0).rgb);
        mean = mix(mean, current, 1.0 / float(uSampleIndex + 1));
        oHistory = vec4(mean, 1.0);
        oColor = oHistory;
        return;
    }

    // Neighbourhood statistics + the closest depth (dilated motion: thin foreground
    // geometry drags its own reprojection instead of the background's).
    vec3 m1 = vec3(0.0);
    vec3 m2 = vec3(0.0);
    float closestDepth = 1.0;
    vec2 closestOffset = vec2(0.0);
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec2 o = vec2(float(x), float(y)) * uTexel;
            vec3 c = toYCoCg(sanitize(texture(uCurrent, vUv + o).rgb));
            m1 += c;
            m2 += c * c;
            if (uStationary) continue;
            float d = texture(uDepth, vUv + o).r;
            if (d < closestDepth) {
                closestDepth = d;
                closestOffset = o;
            }
        }
    }
    m1 /= 9.0;
    m2 /= 9.0;
    vec3 sigma = sqrt(max(m2 - m1 * m1, vec3(0.0)));

    vec2 velocity = vec2(0.0);
    vec3 history;
    if (uStationary) {
        // Same unjittered matrix: Catmull-Rom at a texel centre is the texel itself.
        history = texelFetch(uHistory, ivec2(gl_FragCoord.xy), 0).rgb;
    } else {
        vec2 uvD = vUv + closestOffset;
        vec4 world = uInvViewProj * vec4(uvD * 2.0 - 1.0, closestDepth * 2.0 - 1.0, 1.0);
        world /= world.w;
        vec4 nowClip = uViewProjNoJitter * world;
        vec4 prevClip = uPrevViewProj * world;
        velocity = (nowClip.xy / nowClip.w - prevClip.xy / prevClip.w) * 0.5;
        vec2 prevUv = vUv - velocity;
        if (prevClip.w <= 0.0 || any(lessThan(prevUv, vec2(0.0))) || any(greaterThan(prevUv, vec2(1.0)))) {
            oHistory = vec4(current, 1.0);
            oColor = oHistory;
            return;
        }
        history = sampleHistory(prevUv);
    }

    history = toYCoCg(sanitize(history));
    // Variance clip toward the neighbourhood mean.
    float speed = length(velocity / uTexel);                 // pixels per frame
    float gamma = mix(1.6, 1.0, clamp(speed / 6.0, 0.0, 1.0));
    vec3 boxMin = m1 - gamma * sigma;
    vec3 boxMax = m1 + gamma * sigma;
    vec3 centre = 0.5 * (boxMin + boxMax);
    vec3 halfSize = 0.5 * (boxMax - boxMin) + 1e-5;
    vec3 offset = history - centre;
    vec3 unit = abs(offset / halfSize);
    float maxUnit = max(unit.x, max(unit.y, unit.z));
    if (maxUnit > 1.0) history = centre + offset / maxUnit;
    vec3 historyRgb = max(fromYCoCg(history), vec3(0.0));

    float alpha = mix(0.07, 0.22, clamp(speed / 24.0, 0.0, 1.0));
    // Luminance-weighted blend (Karis): keeps single bright sparkles from flickering.
    float wc = alpha / (1.0 + dot(current, vec3(0.2126, 0.7152, 0.0722)));
    float wh = (1.0 - alpha) / (1.0 + dot(historyRgb, vec3(0.2126, 0.7152, 0.0722)));
    vec3 result = (current * wc + historyRgb * wh) / max(wc + wh, 1e-6);

    oHistory = vec4(result, 1.0);
    oColor = oHistory;
}
