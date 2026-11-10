#version 460 core
// Marine snow sprite: soft round falloff, soft fade against the scene depth
// (no hard intersection with the hull / seabed). Straight-alpha sorted is not
// available for 40k instances, so premultiplied blending is used:
//   blend func (GL_ONE, GL_ONE_MINUS_SRC_ALPHA), rgb already multiplied by alpha.
in vec3 vRadiance;
in float vAlpha;
in float vViewDepth;
in vec2 vLocal;
out vec4 fragColor;

uniform sampler2D uSceneDepth;
uniform float uNear;
uniform float uFar;
uniform float uDepthSoftness;   // metres of soft fade in front of surfaces

float linearize(float d) {
    float z = d * 2.0 - 1.0;
    return 2.0 * uNear * uFar / (uFar + uNear - z * (uFar - uNear));
}

void main() {
    float r2 = dot(vLocal, vLocal);
    if (r2 > 1.0) discard;
    float soft = smoothstep(1.0, 0.1, sqrt(r2));

    float sceneZ = linearize(texelFetch(uSceneDepth, ivec2(gl_FragCoord.xy), 0).r);
    float depthFade = smoothstep(0.0, uDepthSoftness, sceneZ - vViewDepth);

    float a = vAlpha * soft * depthFade;
    fragColor = vec4(vRadiance * a, a);
}
