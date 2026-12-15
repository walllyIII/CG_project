// =============================================================================
// probe_gi.glsl - first-order SH irradiance probes (engine/probes.*), included by
// surface.frag (and by the probe preview pass). Include after the probe textures have
// been bound with ProbeGrid::bind(shader), which also sets uProbeMin / uProbeSize.
//
// probeAmbient(P, N) returns AMBIENT IRRADIANCE / PI (a radiance-like value): multiply
// it by the surface albedo to add the diffuse ambient term. It is zero when the lamps
// are off (the probes bake the actual lights, not a constant).
// =============================================================================
#ifndef PROBE_GI_GLSL
#define PROBE_GI_GLSL

uniform sampler3D uProbeSH0;    // SH coefficient 0 (DC), RGB
uniform sampler3D uProbeSH1;    // SH coefficient 1 = +Y lobe, RGB
uniform sampler3D uProbeSH2;    // SH coefficient 2 = +Z lobe, RGB
uniform sampler3D uProbeSH3;    // SH coefficient 3 = +X lobe, RGB
uniform vec3 uProbeMin;         // world-space corner of the probe volume
uniform vec3 uProbeSize;        // world-space extent of the probe volume

const float kProbeY0 = 0.28209479177;   // 1 / (2 sqrt(pi))
const float kProbeY1 = 0.48860251190;   // sqrt(3 / (4 pi))

vec3 probeAmbient(vec3 P, vec3 N) {
    vec3 uvw = clamp((P - uProbeMin) / max(uProbeSize, vec3(1e-4)), 0.0, 1.0);
    vec3 c0 = texture(uProbeSH0, uvw).rgb;
    vec3 c1 = texture(uProbeSH1, uvw).rgb;
    vec3 c2 = texture(uProbeSH2, uvw).rgb;
    vec3 c3 = texture(uProbeSH3, uvw).rgb;
    vec3 ambient = c0 * kProbeY0 + (c1 * N.y + c2 * N.z + c3 * N.x) * kProbeY1;
    return max(ambient, vec3(0.0));
}

#endif
