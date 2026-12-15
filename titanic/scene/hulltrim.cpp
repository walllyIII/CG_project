#include "scene/hulltrim.hpp"
#include "scene/geo.hpp"
#include "scene/hull.hpp"
#include "engine/log.hpp"
#include "engine/noise.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

// W1-A hull trim: the real relief behind detail the surface shader can only paint.
//
//  A) STRAKE LAP LEDGES. The shell is 14 strakes of 1.83 m counted down from the local
//     sheer (forecastle gunwale fcTop forward of kForecastleEndS, well-deck bulwark top
//     wellTop aft of it). Seams 1..13 are L-profile ribbons following the shell: a
//     3.3 cm outward shelf with a 2.2 cm vertical lip, biting 8 mm into the plating so
//     no gap can open between the ribbon and the shell. They exist only where the seam
//     is on the modelled shell and clear of the sediment (the bow is buried to roughly
//     y = 5 m at the stem, so the lower strakes only emerge further aft) - the ribbon is
//     clipped run-by-run wherever the mud line crosses it.
//  B) PORTHOLE RIMS. Same lattice the hull shader paints (pitch 2.44 m, glass radius
//     0.23 m, rows 2.75/5.45/8.15 m below the local sheer, per-cell hash so only the
//     existing windows get real rims) as a lathed ring protruding 4 cm with a recessed
//     kVoid disc for the unlit interior. The chain-locker 30 m nearest the stem stays
//     paint-only, as specified.
//
// Everything is placed on the analytic shell (halfWidthAt/surfacePoint) plus the knuckle
// bulge hull.cpp adds to the rendered mesh, so geometry and shader detail coincide.
// Starboard is built once and mirrored to port.

namespace hulltrim {
namespace {

using namespace hull::shape;

constexpr float kSeamDrop = kStrakeHeight;   // 1.83 m strakes
constexpr int kSeamCount = 13;
constexpr float kSeamShelf = 0.033f;      // outward shelf width (m)
constexpr float kSeamLip = 0.022f;        // vertical lip height (m)
constexpr float kSeamEmbed = 0.008f;      // profile bites this far into the shell
constexpr float kMinHalfWidth = 0.30f;    // skip the knife-edge stem
constexpr float kMudClearance = 0.12f;    // keep trim this far above the sediment
constexpr float kPortholeSkipS = 30.0f;   // chain locker: no real rims forward of this
// A porthole sits almost exactly on the 3rd seam (row drop 5.45 m vs seam 5.49 m), so the
// lap ledge must stop under the rim there instead of crossing the glass. The gap is
// centred on the porthole in (station, drop) space and is a little narrower than the rim's
// outer edge so the cut ends stay hidden behind the flange.
constexpr float kPortholeLedgeClear = 0.26f;
constexpr int kPortholeSides = 14;        // rim ring segments

// --- shell surface exactly as hull.cpp renders it ------------------------------------
// hull.cpp bulges the forward shell over a narrow height band to form the knuckle; the
// shared analytic halfWidthAt() does not include it, so repeat it here.
float knuckleBulge(float s, float y) {
    const float knuckle = 1.0f - smoothstep(18.0f, 30.0f, s);
    if (knuckle <= 0.0f) return 0.0f;
    const float band = std::exp(-((y - 9.55f) * (y - 9.55f)) / (2.0f * 0.26f * 0.26f));
    return 0.10f * band * knuckle;
}

glm::vec3 shellPoint(float s, float y) {
    return glm::vec3(halfWidthAt(s, y) + knuckleBulge(s, y), y, kZ0 + s);
}

glm::vec3 shellNormal(float s, float y) {
    const float e = 0.06f;
    const float dxds = (shellPoint(s + e, y).x - shellPoint(s - e, y).x) / (2.0f * e);
    const float dxdy = (shellPoint(s, y + e).x - shellPoint(s, y - e).x) / (2.0f * e);
    return glm::normalize(glm::vec3(1.0f, -dxdy, -dxds));
}

float topAt(float s) { return s < kForecastleEndS ? fcTop(s) : wellTop(s); }

float wearAt(float s, float y, float phase) {
    const float n = geo::fbm2(s * 0.45f + phase, y * 0.9f + phase * 0.6f, 2);
    return clamp01(0.18f + 0.5f * n + 0.08f * phase);
}

// --- emit one side, then mirror it ---------------------------------------------------
struct Emitter {
    MeshData& m;
    size_t vertexStart = 0;
    size_t indexStart = 0;
    explicit Emitter(MeshData& mesh) : m(mesh) {}
    void beginSide() {
        vertexStart = m.vertices.size();
        indexStart = m.indices.size();
    }
    // Appends a mirrored copy of everything built since beginSide() (the starboard side
    // stays where it is; this is a copy, not an in-place flip).
    void mirrorToPort() {
        const size_t vertexCount = m.vertices.size() - vertexStart;
        const size_t indexCount = m.indices.size() - indexStart;
        const size_t copyBase = m.vertices.size();
        for (size_t i = 0; i < vertexCount; ++i) {
            Vertex v = m.vertices[vertexStart + i];
            v.position.x = -v.position.x;
            v.normal.x = -v.normal.x;
            m.vertices.push_back(v);
        }
        for (size_t i = 0; i < indexCount; i += 3) {
            const size_t a = (size_t)m.indices[indexStart + i] - vertexStart;
            const size_t b = (size_t)m.indices[indexStart + i + 1] - vertexStart;
            const size_t c = (size_t)m.indices[indexStart + i + 2] - vertexStart;
            m.indices.push_back((uint32_t)(copyBase + a));
            m.indices.push_back((uint32_t)(copyBase + c));   // flipped winding for the mirror
            m.indices.push_back((uint32_t)(copyBase + b));
        }
    }
};

Vertex makeVertex(MeshData& m, const glm::vec3& p, const glm::vec3& n, const glm::vec2& uv, float wear) {
    Vertex v = geo::vertex(p, n, uv, wear);
    v.kind = m.kind;
    return v;
}

// --- strake lap ledges ---------------------------------------------------------------
struct LedgeSample {
    glm::vec3 innerHi, outerHi, outerLo, innerLo;
    glm::vec3 shelfN, faceN, underN;
    glm::vec2 uv;
    float wear = 0.3f;
};

void addSample(std::vector<LedgeSample>& run, float s, float y, float wear) {
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 p = shellPoint(s, y);
    const glm::vec3 n = shellNormal(s, y);
    const glm::vec3 inner = p - n * kSeamEmbed;
    const glm::vec3 outer = p + n * kSeamShelf;
    LedgeSample sample;
    sample.innerHi = inner;
    sample.outerHi = outer;
    sample.outerLo = outer - up * kSeamLip;
    sample.innerLo = inner - up * kSeamLip;
    sample.shelfN = glm::normalize(up + n * 0.28f);
    sample.faceN = glm::normalize(n + up * 0.06f);
    sample.underN = glm::normalize(-up + n * 0.25f);
    sample.uv = glm::vec2(s, y);
    sample.wear = wear;
    run.push_back(sample);
}

void addSeamRun(MeshData& m, const std::vector<LedgeSample>& run) {
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    for (size_t i = 0; i + 1 < run.size(); ++i) {
        const LedgeSample& a = run[i];
        const LedgeSample& b = run[i + 1];
        // outward shelf (top face catches the silt / light)
        geo::quadFacing(m, makeVertex(m, a.innerHi, a.shelfN, a.uv, a.wear),
                        makeVertex(m, b.innerHi, b.shelfN, b.uv, b.wear),
                        makeVertex(m, b.outerHi, b.shelfN, b.uv, b.wear),
                        makeVertex(m, a.outerHi, a.shelfN, a.uv, a.wear), up);
        // vertical lip (the plane that draws the strake shadow line at grazing light)
        geo::quadFacing(m, makeVertex(m, a.outerHi, a.faceN, a.uv, a.wear),
                        makeVertex(m, b.outerHi, b.faceN, b.uv, b.wear),
                        makeVertex(m, b.outerLo, b.faceN, b.uv, b.wear),
                        makeVertex(m, a.outerLo, a.faceN, a.uv, a.wear), a.faceN);
        // closed underside so the ribbon reads solid from below
        geo::quadFacing(m, makeVertex(m, a.outerLo, a.underN, a.uv, a.wear),
                        makeVertex(m, b.outerLo, b.underN, b.uv, b.wear),
                        makeVertex(m, b.innerLo, b.underN, b.uv, b.wear),
                        makeVertex(m, a.innerLo, a.underN, a.uv, a.wear), -up);
    }
    for (int end = 0; end < 2; ++end) {
        const LedgeSample& e = end == 0 ? run.front() : run.back();
        const glm::vec3 nrm(0.0f, 0.0f, end == 0 ? -1.0f : 1.0f);
        geo::quadFacing(m, makeVertex(m, e.innerHi, nrm, e.uv, e.wear),
                        makeVertex(m, e.outerHi, nrm, e.uv, e.wear),
                        makeVertex(m, e.outerLo, nrm, e.uv, e.wear),
                        makeVertex(m, e.innerLo, nrm, e.uv, e.wear), nrm);
    }
}

void addSeam(MeshData& m, float s0, float s1, float seamDrop, float phase,
             const std::vector<glm::vec2>& portholes, int& runs, int& segments) {
    // Stations: an adaptive walk plus, wherever a porthole is close to this seam's height,
    // three extra stations - just outside the clearance zone on both sides (valid, so the
    // run ends exactly under the flange) and one at the centre (invalid, which cuts the
    // ribbon). Without these the ribbon would bridge straight across the window.
    std::vector<float> stations;
    for (float s = s0; s < s1;) {
        stations.push_back(s);
        const float step = std::clamp(0.28f + 0.020f * s, 0.28f, 1.35f);
        s += step;
    }
    stations.push_back(s1);
    for (const glm::vec2& port : portholes) {
        const float dDrop = seamDrop - port.y;
        if (std::abs(dDrop) >= kPortholeLedgeClear) continue;
        const float halfWidth = std::sqrt(kPortholeLedgeClear * kPortholeLedgeClear - dDrop * dDrop);
        for (float s : {port.x - halfWidth - 0.006f, port.x, port.x + halfWidth + 0.006f}) {
            if (s > s0 && s < s1) stations.push_back(s);
        }
    }
    std::sort(stations.begin(), stations.end());

    std::vector<LedgeSample> run;
    auto flush = [&]() {
        if (run.size() >= 2) {
            addSeamRun(m, run);
            segments += (int)run.size() - 1;
            ++runs;
        }
        run.clear();
    };
    for (float s : stations) {
        const float y = topAt(s) - seamDrop;
        bool onShell = y > kShellBottomY + 0.04f && y < topAt(s) - 0.05f;
        if (onShell) {
            const glm::vec3 p = shellPoint(s, y);
            onShell = halfWidthAt(s, y) > kMinHalfWidth &&
                      y > noise::seabedHeight(p.x, p.z) + kMudClearance;
        }
        if (onShell) {
            for (const glm::vec2& port : portholes) {
                const float dDrop = seamDrop - port.y;
                const float ds = s - port.x;
                if (std::abs(dDrop) < kPortholeLedgeClear &&
                    ds * ds + dDrop * dDrop < kPortholeLedgeClear * kPortholeLedgeClear - 1e-4f) {
                    onShell = false;
                    break;
                }
            }
        }
        if (onShell) {
            addSample(run, s, y, wearAt(s, y, phase));
        } else {
            flush();
        }
    }
    flush();
}

// --- porthole rims -------------------------------------------------------------------
// Exact CPU copy of noise.glsl hash12(); must match surface.frag's portHash.
float hash12(float x, float y) {
    const float fx = geo::fractf(x * 0.1031f);
    const float fy = geo::fractf(y * 0.1031f);
    const float d = fx * (fy + 33.33f) + fy * (fx + 33.33f) + fx * (fy + 33.33f);
    const float px = fx + d, py = fy + d, pz = fx + d;
    return geo::fractf((px + py) * pz);
}

void addPorthole(MeshData& m, float s, float y, float wear) {
    const glm::vec3 p = shellPoint(s, y);
    const glm::vec3 n = shellNormal(s, y);
    const geo::Frame f = geo::frameFromY(p, n, glm::vec3(0.0f, 0.0f, 1.0f));

    // Lathed rim, traversed base -> crest -> inward -> down (normals face out/up/in).
    // Protrusion above the shell is ~4 cm (crest at +0.040, base buried in the plating).
    // The inner wall drops to +0.004, just proud of the shell: the shell itself is solid
    // (it has no punched holes), so the dark interior has to sit in front of the painted
    // glass to replace it. The 3.6 cm throat still reads as a recess at grazing light.
    m.kind = surface_kind::kSteel;
    const std::vector<glm::vec2> rim = {
        {0.286f, -0.016f},   // outer base, buried in the shell
        {0.272f, 0.040f},    // chamfer up to the 4 cm proud crest
        {0.212f, 0.040f},    // flat crest (traverse inward -> normal points outward)
        {0.206f, 0.004f},    // inner wall drops almost to the plating
    };
    geo::lathe(m, f, rim, kPortholeSides, wear, false);

    // Near-black interior: a kVoid disc that occludes the shader-painted glass behind it.
    // The shell has no punched holes, so the disc must sit a few mm PROUD of the plating
    // (outward = +Y in this frame) to actually cover the painted window.
    m.kind = surface_kind::kVoid;
    constexpr float kRecess = 0.004f;
    constexpr float kVoidRadius = 0.210f;
    Vertex centre = makeVertex(m, f.point(glm::vec3(0.0f, kRecess, 0.0f)), n, glm::vec2(0.5f), 0.0f);
    std::vector<Vertex> ring;
    ring.reserve((size_t)kPortholeSides);
    for (int a = 0; a < kPortholeSides; ++a) {
        const float ang = geo::kTwoPi * (float)a / (float)kPortholeSides;
        ring.push_back(makeVertex(m,
                                  f.point(glm::vec3(std::cos(ang) * kVoidRadius, kRecess,
                                                    std::sin(ang) * kVoidRadius)),
                                  n, glm::vec2(0.5f), 0.0f));
    }
    for (int a = 0; a < kPortholeSides; ++a) {
        geo::triFacing(m, centre, ring[(size_t)a], ring[(size_t)((a + 1) % kPortholeSides)], n);
    }
    m.kind = surface_kind::kSteel;
}

// Collects the portholes that actually exist on this side (same lattice as the shader),
// as (station, drop below the local sheer) pairs.
std::vector<glm::vec2> portholePlacements(int& present) {
    std::vector<glm::vec2> ports;
    for (int row = 0; row < kPortholeRows; ++row) {
        const float rowDrop = kPortholeRowDrop[row];
        const float rowStart = kPortholeRowStart[row];
        const float rowEnd = kPortholeRowEnd[row];
        const float sMin = std::max(kPortholeSkipS, rowStart);
        const int cell0 = std::max(0, (int)std::ceil((sMin - rowStart) / kPortholePitch - 1e-4f));
        for (int cell = cell0;; ++cell) {
            const float centreS = rowStart + (float)cell * kPortholePitch;
            if (centreS > rowEnd) break;
            if (hash12((float)cell, (float)row * 19.0f + 3.0f) < 0.20f) continue;
            ++present;
            const float y = topAt(centreS) - rowDrop;
            if (y < kShellBottomY + 0.05f) continue;
            const glm::vec3 p = shellPoint(centreS, y);
            if (halfWidthAt(centreS, y) < kMinHalfWidth) continue;
            if (y < noise::seabedHeight(p.x, p.z) + kMudClearance) continue;
            ports.push_back(glm::vec2(centreS, rowDrop));
        }
    }
    return ports;
}

}  // namespace

MeshData build() {
    MeshData m;
    m.kind = surface_kind::kSteel;
    m.vertices.reserve(40000);
    m.indices.reserve(70000);

    Emitter emitter(m);
    int ledgeRuns = 0, ledgeSegments = 0, portsPresent = 0;

    emitter.beginSide();
    const std::vector<glm::vec2> ports = portholePlacements(portsPresent);
    // Seams are measured from the local sheer line, region by region.
    for (int seam = 1; seam <= kSeamCount; ++seam) {
        const float drop = kSeamDrop * (float)seam;
        addSeam(m, 0.0f, kForecastleEndS, drop, 0.37f * (float)seam, ports, ledgeRuns, ledgeSegments);
        addSeam(m, kForecastleEndS, kBreakS, drop, 0.37f * (float)seam + 1.7f, ports, ledgeRuns,
                ledgeSegments);
    }
    for (const glm::vec2& port : ports) {
        const float y = topAt(port.x) - port.y;
        addPorthole(m, port.x, y, wearAt(port.x, y, 0.7f));
    }
    for (int row = 0; row < kPortholeRows; ++row) {
        int count = 0;
        float smin = 1e9f, smax = -1e9f;
        for (const glm::vec2& port : ports) {
            if (std::abs(port.y - kPortholeRowDrop[row]) > 1e-3f) continue;
            ++count;
            smin = std::min(smin, port.x);
            smax = std::max(smax, port.x);
        }
        logger::info("hulltrim:   row %d (drop %.2f): %d rims, s %.1f..%.1f", row,
                     kPortholeRowDrop[row], count, count ? smin : 0.0f, count ? smax : 0.0f);
    }
    emitter.mirrorToPort();

    logger::info("hulltrim: %d lap seams (%d runs, %d segments, %.1f m of ledge per side), "
                 "%zu portholes/side (%zu rims total), %zu tris",
                 kSeamCount, ledgeRuns, ledgeSegments, (float)ledgeSegments,
                 ports.size(), ports.size() * 2, m.triangles());
    return m;
}

}  // namespace hulltrim