#include "scene/railings.hpp"
#include "scene/geo.hpp"
#include "scene/hull.hpp"
#include "scene/oxide.hpp"

#include <cmath>
#include <vector>

// The forecastle railing - the most recognisable silhouette of the wreck.
// Open rail: slender stanchions every 5 ft carrying a top rail and three courses of
// round bar, standing on the gunwale bar (the Olympic class had no solid bulwark at
// the bow). Eleven decades on the bottom have left it slightly out of true: every
// stanchion leans a little and the bars sag between them.
//
// In 2024 a 4.5 m section of the PORT rail, just aft of the stem, was found to have
// fallen to the sea bed; the gap is modelled here and the fallen section lies in the
// mud below it (see debris.cpp).
namespace railings {
namespace {

using namespace hull::shape;

constexpr float kCourseHeight[kCourses] = {0.27f, 0.53f, 0.79f, 1.07f};
constexpr float kBarRadius = 0.017f;
constexpr float kTopRailRadius = 0.026f;
constexpr float kStanchionRadius = 0.027f;

glm::vec3 base(float s, float side) {
    const float y = fcTop(s);
    return glm::vec3(side * (halfWidthAt(s, y) - 0.085f), y + 0.02f, kZ0 + s);
}

// Lean of the stanchion at station s (metres of offset at the top rail).
glm::vec3 lean(float s, float side) {
    const float a = geo::vnoise2(s * 0.41f + (side > 0.0f ? 11.0f : 47.0f), 3.7f) - 0.5f;
    const float b = geo::vnoise2(s * 0.37f + (side > 0.0f ? 23.0f : 71.0f), 9.1f) - 0.5f;
    const float hinge = (s-(side>0.f?17.4f:11.45f))/2.38f;
    const float folded = std::exp(-hinge*hinge);
    const float broken = glm::smoothstep(0.f,2.2f,s-28.f);
    return glm::vec3(side * (.19f*a + .02f-.53f*folded+.16f*broken),
                     -.41f*folded - .23f*broken + .103f*b, .14f*b+.22f*folded);
}

}  // namespace

glm::vec3 railPoint(float s, float side, int course) {
    const float h = kCourseHeight[course];
    return base(s, side) + glm::vec3(0.0f, h, 0.0f) + lean(s, side) * (h / kCourseHeight[kCourses - 1]);
}

bool present(float s, float side) {
    if (s < kFirstS || s > kLastS) return false;
    return !(side < 0.0f && s > kRailGapS0 && s < kRailGapS1);
}

MeshData build() {
    MeshData m;
    m.kind = surface_kind::kRail;
    geo::Rng patina(4107u), rust(31142u);

    for (int sideIndex = 0; sideIndex < 2; ++sideIndex) {
        const float side = sideIndex == 0 ? 1.0f : -1.0f;      // +1 starboard, -1 port
        const bool gapSide = side < 0.0f;
        const float gap0 = kRailGapS0, gap1 = kRailGapS1;

        std::vector<float> stations;
        for (float s = kFirstS; s <= kLastS + 0.01f; s += kSpacing) stations.push_back(s);

        // stanchions
        for (float s : stations) {
            if (gapSide && s > gap0 + 0.05f && s < gap1 - 0.05f) continue;
            const glm::vec3 foot = base(s, side) - glm::vec3(0.0f, 0.03f, 0.0f);
            const glm::vec3 top = railPoint(s, side, kCourses - 1) + glm::vec3(0.0f, 0.015f, 0.0f);
            geo::tube(m, {foot, glm::mix(foot, top, 0.5f), top}, kStanchionRadius, 6, 0.30f + 0.4f * geo::hash1(s * 3.1f + side));
            // Cast collars grip each course. Their exposed edges collect
            // rough mineral crust. Reduce the thickness on the lower bars.
            for(int j=0;j<kCourses;++j) {
                auto q=railPoint(s,side,j);
                auto axis=glm::normalize(top-foot);
                float r=j==kCourses-1?.044f:.038f;
                geo::cylinder(m,q-axis*.039f,q+axis*.018f,r,r*.93f,8,.57f);
                if(s<12.f && rust.next()>.32f) {
                    glm::vec3 out=glm::normalize(glm::vec3(side,-.09f,-.47f));
                    glm::vec3 along=glm::normalize(glm::cross(out,axis));
                    glm::vec3 ledge=q+out*(.67f*r)-.014f*axis;
                    oxide::margin(&m,rust,ledge-along*.035f,ledge+along*.035f,out,
                                  .029f,rust.range(.09f,.37f));
                    if(rust.next()<.56f)
                        oxide::seam(&m,rust,ledge,ledge-.18f*axis-.016f*out,out,.037f);
                }
                if(patina.next()<.6f) {
                    for(int k=0;k<3;++k) {
                        glm::vec3 o=q+glm::vec3(side*.027f,patina.range(-.074f,.015f),patina.signedUnit()*.022f);
                        float w=patina.range(.013f,.028f);
                        geo::blob(m,o,{w,w*1.63f,w*1.3f},.46f,patina.nextU32(),3,5,.79f);
                    }
                }
            }
            // palm (foot casting)
            geo::cylinder(m, foot, foot + glm::vec3(0.0f, 0.05f, 0.0f), 0.060f, 0.045f, 6, 0.4f);
        }

        // bars: one swept tube per course and per unbroken run
        auto run = [&](float s0, float s1) {
            for (int course = 0; course < kCourses; ++course) {
                std::vector<glm::vec3> path;
                const int steps = std::max(2, (int)std::round((s1 - s0) / (0.5f * kSpacing)));
                for (int i = 0; i <= steps; ++i) {
                    const float s = s0 + (s1 - s0) * (float)i / (float)steps;
                    glm::vec3 p = railPoint(s, side, course);
                    // sag between stanchions, largest for the light lower bars
                    const float phase = (s - kFirstS) / kSpacing;
                    const float mid = std::abs(std::sin(3.14159265f * phase));
                    p.y -= mid * (course == kCourses - 1 ? 0.009f : 0.026f) * (0.4f + 1.2f * geo::hash1(std::floor(phase) * 7.7f + (float)course + side));
                    path.push_back(p);
                }
                geo::tube(m, path, course == kCourses - 1 ? kTopRailRadius : kBarRadius, 5,
                          0.25f + 0.35f * geo::hash1((float)course * 5.3f + s0 + side), true);
            }
        };
        if (gapSide) {
            run(kFirstS, gap0);
            run(gap1, kLastS);
            // The broken ends: bars bent outward and down where the section tore away.
            for (int end = 0; end < 2; ++end) {
                const float s = end == 0 ? gap0 : gap1;
                const float dir = end == 0 ? 1.0f : -1.0f;
                for (int course = 1; course < kCourses; ++course) {
                    const glm::vec3 p0 = railPoint(s, side, course);
                    const float len = 0.35f + 0.5f * geo::hash1((float)course * 3.3f + s);
                    std::vector<glm::vec3> path = {p0};
                    for (int k = 1; k <= 4; ++k) {
                        const float t = (float)k / 4.0f;
                        path.push_back(p0 + glm::vec3(side * 0.22f * t * t, -0.30f * t * t * len, dir * len * t));
                    }
                    geo::tube(m, path, course == kCourses - 1 ? kTopRailRadius : kBarRadius, 5, 0.7f, true);
                }
            }
        } else {
            run(kFirstS, kLastS);
        }
    }

    // Each curved bar passes through the same centre post, even when
    // irregular lean at the first port and starboard stations differs.
    const glm::vec3 foot(0.f,fcTop(.2f)-.02f,kZ0+.16f);
    const glm::vec3 up(0,1,0);
    const glm::vec3 front(0,0,-1);
    for (int course = 0; course < kCourses; ++course) {
        const glm::vec3 port = railPoint(kFirstS, -1.0f, course);
        const glm::vec3 starboard = railPoint(kFirstS, 1.0f, course);
        const glm::vec3 nose=foot+(kCourseHeight[course]+.032f)*up;
        const glm::vec3 control=2.f*nose-.5f*(port+starboard);
        geo::cylinder(m,nose-.036f*up,nose+.028f*up,.051f,.043f,9,.66f);
        oxide::margin(&m,rust,nose+.03f*front-glm::vec3(.037f,0,0),
                      nose+.03f*front+glm::vec3(.037f,0,0),front,.042f,.18f);
        oxide::seam(&m,rust,nose+.025f*front,nose+.027f*front-.216f*up,front,.036f);
        std::vector<glm::vec3> path;
        const int steps = 8;
        for (int i = 0; i <= steps; ++i) {
            const float t = (float)i / (float)steps;
            // quadratic Bezier port -> nose -> starboard
            path.push_back((1.0f - t) * (1.0f - t) * port + 2.0f * t * (1.0f - t) * control + t * t * starboard);
        }
        geo::tube(m, path, course == kCourses - 1 ? kTopRailRadius : kBarRadius, 5, 0.4f, false);
    }
    // Stem-head stanchion (the "king post" of the famous bow shot).
    geo::cylinder(m,foot,foot+up*(kCourseHeight[kCourses-1]+.096f),.034f,.030f,8,.4f);
    geo::cylinder(m,foot-.022f*up,foot+.126f*up,.080f,.049f,9,.6f);
    return m;
}

}  // namespace railings
