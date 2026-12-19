#include "scene/collision.hpp"

#include "engine/log.hpp"
#include "engine/noise.hpp"
#include "scene/deformation.hpp"
#include "scene/hull.hpp"
#include "scene/well_contact.hpp"
#include "scene/slide.hpp"
#include "scene/stern.hpp"
#include "scene/break_plant.hpp"
#include "scene/case_collision.hpp"
#include "scene/rooms.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

// Analytic collision for the bow wreck (v2 M3). Frame: metres, +Y up, bow -Z,
// world z = kZ0 + s, +X starboard.
//
// The wreck is modelled as a union of analytic solids whose faces are horizontal
// (deck / bulwark caps), transverse (bulkheads, deck tiers, the break) or the flared
// shell (hull::shape::halfWidthAt). Keep in sync with the W1 builders:
//   hull.cpp           shell (points), forecastle deck, well floor, break bulkhead
//   superstructure.cpp C/B/A-deck tiers, forward bulkhead, bridge wings, wheelhouse
//                      stub, collapsed officers' / Marconi deckhouse, boat-deck camber
//   boatdeck.cpp       boat-deck camber (same kDeckCamber), funnel rims (not collidable)
//
// The ADS is a vertical capsule with its feet at "position" (header contract). Thin
// boat-deck furniture (davits, railing, telemotor, funnel rims) is deliberately not
// collidable: catching on 5 cm tubes makes walking feel awful and nothing there is
// meant to be stood on in W2.
namespace collision {
namespace {

using namespace hull::shape;

// ---------------------------------------------------------------------------
// layout copied from the builders (same constants, evaluated on the shared plan)
// ---------------------------------------------------------------------------
constexpr float kBInset = 0.15f;             // B-deck wall inset behind the C-deck wall
constexpr float kHouseS0 = 131.2f;           // collapsed officers' / Marconi deckhouse
constexpr float kHouseS1 = 141.6f;
constexpr float kHouseHalf = 4.3f;
constexpr float kHouseTop = 23.10f;
constexpr float kWheelS0 = 62.90f;           // ruined wheelhouse stub on the boat deck
constexpr float kWheelS1 = 69.60f;
constexpr float kWheelHalf = 5.40f;
constexpr float kWheelTop = 23.00f;
constexpr float kWingS0 = 60.97f;            // bridge-wing platform slabs
constexpr float kWingS1 = 63.33f;
constexpr float kWingInner = 5.40f;
constexpr float kWingOuter = 11.90f;
constexpr float kWingTop = 21.28f;

constexpr float kEps = 1e-4f;
constexpr float kMaxPush = 0.90f;            // metres of push-out per iteration

// W5 stern collision switch: TITANIC_STERN_COLLISION=0 disables it (geometry-only build,
// debugging a capture, or if the stern mesh is removed). Enabled by default.
bool sternCollisionEnabled() {
    static const bool enabled = [] {
        const char* env = std::getenv("TITANIC_STERN_COLLISION");
        return !(env && env[0] == '0');
    }();
    return enabled;
}

// ---------------------------------------------------------------------------
// tier plan widths (mirrors superstructure.cpp cHalf/bHalf/aHalf/dHalf)
// ---------------------------------------------------------------------------
inline float cHalf(float s) { return std::max(2.0f, superHalf(s)); }
inline float bHalf(float s) { return std::max(2.0f, superHalf(s) - kBInset); }
inline float aHalf(float s) { return std::max(2.0f, aDeckHalf(s)); }
inline float dHalf(float s) { return std::max(2.0f, boatDeckHalf(s)); }
// Inner face of the well-deck bulwark (superstructure.cpp bulwarkInner, less its cap).
inline float bulwarkInner(float s) { return std::max(2.0f, halfWidthAt(s, wellTop(s)) - 0.16f); }

// Boat-deck surface: the camber published in hull.hpp and used by both W1 builders.
inline float boatDeckSurface(float s, float x) {
    const float hw = std::max(0.5f, dHalf(s));
    const float u = std::min(1.0f, std::fabs(x) / hw);
    return kBoatDeckY + kDeckCamber * (1.0f - u * u);
}

// ---------------------------------------------------------------------------
// signed distance to one solid: positive inside, plus the outward normal of the
// nearest face (the direction a penetrating sphere is pushed)
// ---------------------------------------------------------------------------
struct Sd {
    float d = -1e9f;
    glm::vec3 n{0.0f, 1.0f, 0.0f};
};

inline void takeMinFace(Sd& r, float d, const glm::vec3& n) {
    if (d < r.d) {
        r.d = d;
        r.n = n;
    }
}

// Slab: s in [s0,s1], y in [y0,y1], |x| <= half.
inline Sd slabSd(const glm::vec3& p, float s0, float s1, float y0, float y1, float half) {
    const float s = p.z - kZ0;
    Sd r{s - s0, glm::vec3(0.0f, 0.0f, -1.0f)};
    takeMinFace(r, s1 - s, glm::vec3(0.0f, 0.0f, 1.0f));
    takeMinFace(r, p.y - y0, glm::vec3(0.0f, -1.0f, 0.0f));
    takeMinFace(r, y1 - p.y, glm::vec3(0.0f, 1.0f, 0.0f));
    takeMinFace(r, half - std::fabs(p.x), glm::vec3(p.x >= 0.0f ? 1.0f : -1.0f, 0.0f, 0.0f));
    return r;
}

// Ring wall: s in [s0,s1], y in [y0,y1], inner <= |x| <= outer.
inline Sd ringSd(const glm::vec3& p, float s0, float s1, float y0, float y1, float inner, float outer) {
    const float s = p.z - kZ0;
    const float ax = std::fabs(p.x);
    const float sx = p.x >= 0.0f ? 1.0f : -1.0f;
    Sd r{s - s0, glm::vec3(0.0f, 0.0f, -1.0f)};
    takeMinFace(r, s1 - s, glm::vec3(0.0f, 0.0f, 1.0f));
    takeMinFace(r, p.y - y0, glm::vec3(0.0f, -1.0f, 0.0f));
    takeMinFace(r, y1 - p.y, glm::vec3(0.0f, 1.0f, 0.0f));
    takeMinFace(r, ax - inner, glm::vec3(-sx, 0.0f, 0.0f));
    takeMinFace(r, outer - ax, glm::vec3(sx, 0.0f, 0.0f));
    return r;
}

// Hull body: the shell below the weather deck, s 0..kBreakS. No bottom face: the hull
// is buried and the sediment always stops the capsule first.
inline Sd hullBodySd(const glm::vec3& p) {
    const float s = p.z - kZ0;
    float top;
    if (s < kForecastleEndS) top = fcDeck(s);
    else if (s < kSuperstructureS0) top = wellFloor(s);
    else top = wellTop(s);
    const float ss = std::min(std::max(s, 0.0f), kBreakS);
    const float half = halfWidthAt(ss, clampf(p.y, kShellBottomY, kDeckRefY));
    Sd r{half - std::fabs(p.x), glm::vec3(p.x >= 0.0f ? 1.0f : -1.0f, 0.0f, 0.0f)};
    takeMinFace(r, top - p.y, glm::vec3(0.0f, 1.0f, 0.0f));
    // raked stem leading edge
    takeMinFace(r, s - stemS(clampf(p.y, kShellBottomY, kStemHeadY)), glm::vec3(0.0f, 0.0f, -1.0f));
    takeMinFace(r, kBreakS - s, glm::vec3(0.0f, 0.0f, 1.0f));
    return r;
}

// ---------------------------------------------------------------------------
// the union: signed distance (positive inside) + exit normal
// ---------------------------------------------------------------------------
inline Sd takeMax(Sd best, const Sd& candidate) {
    if (candidate.d > best.d) best = candidate;
    return best;
}

Sd hullSd(const glm::vec3& p) {
    Sd best = hullBodySd(p);
    auto frames=slide::contact(p);
    best=takeMax(best,Sd{frames.inside,frames.normal});
    auto casings=deck_remains::contact(p);
    best=takeMax(best,Sd{casings.inside,casings.normal});
    // Analytic proxies share the barrel axes and bent walkway with the mesh.
    // Keep even distant rays conservative as the pipe projects past z=145.
    if (p.z>131.f && p.y<24.f) {
        const auto plant=break_plant::contact(p);
        best=takeMax(best,Sd{plant.inside,plant.normal});
    }
    const float s = p.z - kZ0;

    // --- forecastle break bulkhead at s = 34 (the 2.4 m step down to the well deck) --
    if (s > kForecastleEndS - 2.0f && s < kForecastleEndS + 2.0f) {
        const float half = halfWidthAt(kForecastleEndS, fcTop(kForecastleEndS));
        best = takeMax(best, slabSd(p, kForecastleEndS - 0.12f, kForecastleEndS + 0.12f,
                                    wellFloor(kForecastleEndS), fcTop(kForecastleEndS), half));
    }
    // --- well deck: side bulwark rims --------------------------------------------
    if (s > kForecastleEndS - 1.5f && s < kSuperstructureS0 + 1.5f) {
        const float ss = clampf(s, kForecastleEndS, kSuperstructureS0);
        const float inner = halfWidthAt(ss, wellFloor(ss)) - 0.16f;
        const float outer = wellDeckHalf(ss);
        best = takeMax(best, ringSd(p, kForecastleEndS, kSuperstructureS0, wellFloor(ss), wellTop(ss),
                                    std::max(0.5f, inner), outer));
    }
    // --- well deck: aft bulkhead at s = 61 (the face that rises behind the well deck) --
    if (s > kSuperstructureS0 - 2.0f && s < kSuperstructureS0 + 1.0f) {
        const float yb = wellFloor(kSuperstructureS0);
        best = takeMax(best, slabSd(p, kSuperstructureS0 - 0.12f, kSuperstructureS0 + 0.10f,
                                    yb - 0.55f, wellTop(kSuperstructureS0) + 0.02f,
                                    bulwarkInner(kSuperstructureS0) + 0.02f));
    }
    // --- superstructure tiers, s 61..149 -----------------------------------------
    if (s > kSuperstructureS0 - 1.0f && s < kBreakS + 1.0f) {
        const float yBase = wellTop(s) - 0.03f;
        const float c=rift::height(kCDeckY,p.x,p.z);
        const float b=rift::height(kBDeckY,p.x,p.z);
        const float a=rift::height(kPromenadeDeckY,p.x,p.z);
        best=takeMax(best,slabSd(p,kSuperstructureS0,kBreakS,yBase,c,cHalf(s)));
        best=takeMax(best,slabSd(p,kSuperstructureS0,kBreakS,c,b,bHalf(s)));
        best=takeMax(best,slabSd(p,kSuperstructureS0,kBreakS,b,a,aHalf(s)));
        best=takeMax(best,slabSd(p,kSuperstructureS0,kBreakS,a,
                                   rift::height(boatDeckSurface(s,p.x),p.x,p.z),dHalf(s)));
        // bridge wings (thin slabs cantilevered forward of the bridge front)
        best = takeMax(best, ringSd(p, kWingS0, kWingS1, 21.02f, kWingTop, kWingInner, kWingOuter));
        // ruined wheelhouse stub
        best = takeMax(best, slabSd(p, kWheelS0, kWheelS1, kBoatDeckY, kWheelTop, kWheelHalf));
        // collapsed officers' / Marconi deckhouse
        best = takeMax(best, slabSd(p, kHouseS0, kHouseS1, kBoatDeckY, kHouseTop, kHouseHalf));
    }
    return best;
}

// ---------------------------------------------------------------------------
// walkable top surface of the wreck at a column (world x,z); -1e9 when outside
// ---------------------------------------------------------------------------
float walkTopAt(float x, float z) {
    const float s = z - kZ0;
    if (s < 0.0f || s > kBreakS) return -1e9f;
    const float ax = std::fabs(x);
    float top;
    if (s < kForecastleEndS) {
        if (ax > halfWidthAt(s, fcDeck(s))) return -1e9f;
        top = fcDeck(s);
    } else if (s < kSuperstructureS0) {
        const float outer = wellDeckHalf(s);
        if (ax > outer) return -1e9f;
        // the bulwark rim is a real 0.16 m plate: its top is walkable, the floor inside it is not
        const float inner = halfWidthAt(s, wellFloor(s)) - 0.16f;
        top = (ax > std::max(0.5f, inner)) ? wellTop(s) : wellFloor(s);
    } else {
        if (ax > wellDeckHalf(s)) return -1e9f;
        top = wellTop(s);                                   // shelter-deck ledge
        if (ax <= dHalf(s)) top = boatDeckSurface(s, x);    // boat deck
        else if (ax <= bHalf(s)) top = kBDeckY;             // B-deck tier roof
        else if (ax <= cHalf(s)) top = kCDeckY;             // C-deck tier roof
        top=std::max(rift::height(top,x,z),deck_remains::top(x,z));
        if (s >= kWingS0 && s <= kWingS1 && ax >= kWingInner && ax <= kWingOuter) {
            top = std::max(top, kWingTop);
        }
        if (s >= kWheelS0 && s <= kWheelS1 && ax <= kWheelHalf) top = std::max(top, kWheelTop);
        if (s >= kHouseS0 && s <= kHouseS1 && ax <= kHouseHalf) top = std::max(top, kHouseTop);
    }
    return top;
}

// ---------------------------------------------------------------------------
// W3 interiors: carved rooms
// ---------------------------------------------------------------------------
// A carved room is the room AABB (free space) plus a prism around the portal quad, i.e. the
// opening through the hull. The scene registers every interior it builds; the capsule then
// passes through the opening and swims freely inside instead of being pushed out by the
// hull solid. Room walls/floors are not collidable yet (W3 scope); groundHeight(feet)
// reports the room floor so the ADS controller has a surface under it.
struct Passage {
    glm::vec3 quad{0.f};
    glm::vec3 u{1,0,0},v{0,1,0},n{0,0,1};
    float halfU=0.f,halfV=0.f;
    float interiorSign=-1.f;
    bool side=false;
    bool hasFloor=true;
};
struct CarvedRoom {
    glm::vec3 lo{0.f},hi{0.f};
    Passage main;
    std::vector<Passage> extra;
    float floorY=0.f;
    bool enabled=true;
};

std::vector<CarvedRoom> g_carved;

constexpr float kPortalInplaneMargin = 0.85f;  // capsule radius + slack
constexpr float kPortalHalfDepth = 4.0f;       // along the portal normal (funnel throats)
constexpr float kRoomFloorLift = 0.20f;        // room AABBs carry a margin below the floor
constexpr float kRoomEntryDepth = 0.45f;       // feet must be this far past the portal plane

bool insideAabb(const glm::vec3& lo, const glm::vec3& hi, const glm::vec3& p) {
    return p.x >= lo.x && p.x <= hi.x && p.y >= lo.y && p.y <= hi.y && p.z >= lo.z && p.z <= hi.z;
}

bool inPassage(const Passage& r, const glm::vec3& p) {
    const glm::vec3 d = p - r.quad;
    if(r.side) {
        return std::fabs(glm::dot(d,r.u))<=r.halfU && std::fabs(glm::dot(d,r.v))<=r.halfV &&
               std::fabs(glm::dot(d,r.n))<=1.05f;
    }
    return std::fabs(glm::dot(d, r.u)) <= r.halfU && std::fabs(glm::dot(d, r.v)) <= r.halfV &&
           std::fabs(glm::dot(d, r.n)) <= kPortalHalfDepth;
}

bool inPortalPrism(const CarvedRoom& room,const glm::vec3& p) {
    if(inPassage(room.main,p))return true;
    for(const auto& extra:room.extra)if(inPassage(extra,p))return true;
    return false;
}

Passage makePassage(glm::vec3 lo,glm::vec3 hi,const glm::vec4 portal[4]) {
    Passage r;
    const glm::vec3 c0(portal[0]);
    const glm::vec3 c1(portal[1]);
    const glm::vec3 c2(portal[2]);
    const glm::vec3 c3(portal[3]);
    r.quad = 0.25f * (c0 + c1 + c2 + c3);
    const glm::vec3 du = c1 - c0;
    const glm::vec3 dv = c3 - c0;
    const float lenU = glm::length(du);
    const float lenV = glm::length(dv);
    if (lenU > 1.0e-3f && lenV > 1.0e-3f) {
        r.u = du / lenU;
        glm::vec3 vv = dv - r.u * glm::dot(dv, r.u);
        const float lenVv = glm::length(vv);
        if (lenVv > 1.0e-3f) {
            r.v = vv / lenVv;
            r.n = glm::normalize(glm::cross(r.u, r.v));
            r.halfU = 0.5f * lenU + kPortalInplaneMargin;
            r.halfV = 0.5f * lenV + kPortalInplaneMargin;
            const glm::vec3 roomCentre = 0.5f * (lo + hi);
            r.interiorSign = glm::dot(roomCentre - r.quad, r.n) >= 0.0f ? 1.0f : -1.0f;
            // a real room hangs below its entrance (portal near the AABB top); a throat
            // volume sits above its quad and must not act as a floor when descending it
            r.side=std::abs(r.n.y)<.20f;
            r.hasFloor = r.side || roomCentre.y < r.quad.y - 0.30f;
            if(r.side) {
                // A side entry is a horizontal passage, not a shaft.
                // Leave headroom for the capsule near the uneven sill.
                r.halfU=.5f*lenU+.03f;
                r.halfV=.5f*lenV+.173f;
            }
        }
    }
    return r;
}

// Free space for the capsule solver: the room box or the portal prism.
bool pointCarved(const glm::vec3& p) {
    for (const CarvedRoom& r : g_carved) {
        if (!r.enabled) continue;
        if (insideAabb(r.lo, r.hi, p) || inPortalPrism(r, p)) return true;
    }
    return false;
}

// Room floor for the y-aware ground query. Only counts when the point is really inside the
// room (past the portal plane, or in the portal prism), so a capsule standing on the deck
// above a room keeps using that deck instead of the room floor.
float carvedFloorAt(const glm::vec3& feet) {
    for (const CarvedRoom& r : g_carved) {
        if (!r.enabled || !r.main.hasFloor) continue;
        if (inPortalPrism(r, feet)) return r.floorY;
        if(r.main.side && insideAabb(r.lo,r.hi,feet))return r.floorY;
        if (!insideAabb(r.lo, r.hi, feet)) continue;
        if (glm::dot(feet - r.main.quad, r.main.n) * r.main.interiorSign > kRoomEntryDepth) return r.floorY;
    }
    return -1.0e9f;
}

// ---------------------------------------------------------------------------
// debug: TITANIC_COLLISION_DEBUG=1 runs a logged self-test on first use
// ---------------------------------------------------------------------------
bool g_checked = false;

void selfTest() {
    int passed = 0, failed = 0;
    auto check = [&](const char* what, bool ok, const char* detail) {
        if (ok) { ++passed; logger::info("[collision] PASS  %-28s %s", what, detail); }
        else { ++failed; logger::warn("[collision] FAIL  %-28s %s", what, detail); }
    };
    char buf[256];

    // ground height on the three deck levels and on the sediment
    const float gFc = groundHeight(0.0f, 5.0f);       // forecastle deck (s = 11)
    std::snprintf(buf, sizeof(buf), "forecastle deck y=%.2f (fcDeck(11)=%.2f)", gFc, fcDeck(11.0f));
    check("ground: forecastle", std::fabs(gFc - fcDeck(11.0f)) < 0.05f, buf);
    const float gWell = groundHeight(0.0f, 45.0f);    // well deck (s = 51)
    std::snprintf(buf, sizeof(buf), "well deck y=%.2f (wellFloor(51)=%.2f)", gWell, wellFloor(51.0f));
    check("ground: well deck", std::fabs(gWell - wellFloor(51.0f)) < 0.05f, buf);
    const float gBoat = groundHeight(0.0f, 100.0f);   // boat deck (s = 106, centreline)
    std::snprintf(buf, sizeof(buf), "boat deck y=%.2f (21+camber=%.2f)", gBoat, 21.0f + kDeckCamber);
    check("ground: boat deck", std::fabs(gBoat - (21.0f + kDeckCamber)) < 0.05f, buf);
    const float gSea = groundHeight(40.0f, 100.0f);   // outboard -> sediment
    std::snprintf(buf, sizeof(buf), "sediment y=%.2f (noise=%.2f)", gSea, deformation::heightAt(40.0f, 100.0f));
    check("ground: sediment", std::fabs(gSea - deformation::heightAt(40.0f, 100.0f)) < 0.02f, buf);

    // inside hull: hull volume below the forecastle, superstructure, open air, outboard
    check("inside: hull volume", insideHull(glm::vec3(0.0f, 8.0f, 20.0f)), "point below forecastle deck");
    check("inside: superstructure", insideHull(glm::vec3(10.0f, 15.0f, kZ0 + 120.0f)),
          "point inside the B-deck block (clear of the W3 rooms)");
    check("inside: above deck", !insideHull(glm::vec3(0.0f, 24.0f, 100.0f)), "point 3 m above boat deck");
    check("inside: outboard", !insideHull(glm::vec3(20.0f, 5.0f, 100.0f)), "point 8 m off the side");
    check("inside: stem front", !insideHull(glm::vec3(0.0f, 10.0f, -20.0f)), "point forward of the stem");

    // raycasts
    glm::vec3 n(0.0f);
    const float tDeck = raycast(glm::vec3(0.0f, 40.0f, 100.0f), glm::vec3(0.0f, -1.0f, 0.0f), 45.0f, &n);
    std::snprintf(buf, sizeof(buf), "boat-deck hit t=%.2f expected %.2f n=(%.1f %.1f %.1f)", tDeck,
                  40.0f - (21.0f + kDeckCamber), n.x, n.y, n.z);
    check("ray: down onto boat deck", tDeck > 0.0f && std::fabs(tDeck - (40.0f - 21.0f - kDeckCamber)) < 0.15f, buf);
    const float tFront = raycast(glm::vec3(0.0f, 10.0f, -30.0f), glm::vec3(0.0f, 0.0f, 1.0f), 60.0f, &n);
    std::snprintf(buf, sizeof(buf), "stem hit t=%.2f expected %.2f n=(%.2f %.2f %.2f)", tFront,
                  30.0f + kZ0 + stemS(10.0f), n.x, n.y, n.z);
    check("ray: into the stem", tFront > 0.0f && std::fabs(tFront - (30.0f + kZ0 + stemS(10.0f))) < 0.25f, buf);
    const float tSea = raycast(glm::vec3(30.0f, 30.0f, 100.0f), glm::vec3(0.0f, -1.0f, 0.0f), 60.0f, &n);
    std::snprintf(buf, sizeof(buf), "sediment hit t=%.2f expected %.2f n.y=%.2f", tSea,
                  30.0f - deformation::heightAt(30.0f, 100.0f), n.y);
    check("ray: down onto sediment", tSea > 0.0f && std::fabs(tSea - (30.0f - deformation::heightAt(30.0f, 100.0f))) < 0.2f, buf);
    const float tMiss = raycast(glm::vec3(0.0f, 60.0f, 100.0f), glm::vec3(0.0f, 1.0f, 0.0f), 30.0f, &n);
    check("ray: misses into the water", tMiss == 0.0f, "upward ray must return 0");

    // capsule: dropped onto the forecastle deck -> rests with the feet on the deck
    {
        glm::vec3 pos(0.0f, 11.0f, 5.0f);   // below the deck
        glm::vec3 vel(0.0f, -0.5f, 0.0f);
        const bool pushed = resolveCapsule(pos, vel, 0.6f, 2.1f, 0.35f, 1.0f / 120.0f);
        std::snprintf(buf, sizeof(buf), "feet y=%.3f deck=%.3f vel.y=%.2f pushed=%d", pos.y,
                      fcDeck(11.0f), vel.y, (int)pushed);
        check("capsule: lands on forecastle", pushed && std::fabs(pos.y - fcDeck(11.0f)) < 0.08f && vel.y >= -0.01f, buf);
    }
    // capsule: pushed out of the hull side (swim into the plating) -> tangential kept
    {
        glm::vec3 pos(12.0f, 5.0f, 66.0f);
        glm::vec3 vel(-2.0f, 0.0f, 1.5f);
        const bool pushed = resolveCapsule(pos, vel, 0.6f, 2.1f, 0.35f, 1.0f / 120.0f);
        const float hullHalf = halfWidthAt(66.0f, 5.6f);
        std::snprintf(buf, sizeof(buf), "x=%.2f hullHalf=%.2f vel=(%.2f %.2f %.2f) pushed=%d", pos.x, hullHalf,
                      vel.x, vel.y, vel.z, (int)pushed);
        check("capsule: shell push-out", pushed && pos.x > hullHalf + 0.6f - 0.10f && std::fabs(vel.x) < 0.1f &&
                                              std::fabs(vel.z - 1.5f) < 0.15f, buf);
    }
    // capsule: stands on the well deck, blocked by the superstructure front bulkhead at 61
    {
        const float y = wellFloor(58.0f);
        glm::vec3 pos(0.0f, y, kZ0 + 60.9f);   // front of the capsule already in the bulkhead
        glm::vec3 vel(0.0f, 0.0f, 2.0f);       // walking aft (+z)
        resolveCapsule(pos, vel, 0.6f, 2.1f, 0.35f, 1.0f / 120.0f);
        std::snprintf(buf, sizeof(buf), "s=%.2f z=%.2f vel.z=%.2f", pos.z - kZ0, pos.z, vel.z);
        check("capsule: blocked by s=61 bulkhead", pos.z - kZ0 < kSuperstructureS0 - 0.4f && std::fabs(vel.z) < 0.1f, buf);
    }
    // capsule: never left inside the solid after recovery from a bad teleport
    {
        glm::vec3 pos(0.0f, 8.0f, 20.0f);   // deep inside the forecastle hull
        glm::vec3 vel(0.0f);
        resolveCapsule(pos, vel, 0.6f, 2.1f, 0.35f, 1.0f / 120.0f);
        const bool insideFeet = insideHull(pos);
        const bool insideHead = insideHull(pos + glm::vec3(0.0f, 2.1f, 0.0f));
        std::snprintf(buf, sizeof(buf), "recovered to (%.1f %.1f %.1f) feetInside=%d headInside=%d", pos.x, pos.y, pos.z,
                      (int)insideFeet, (int)insideHead);
        check("capsule: teleport recovery", !insideFeet && !insideHead, buf);
    }
    // W5 stern: the coarse solid must agree with the geometry placement
    {
        const glm::vec3 onPile = stern::worldFromLocal(glm::vec3(0.0f, 2.0f, 60.0f));
        const glm::vec3 abovePile = stern::worldFromLocal(glm::vec3(0.0f, 9.0f, 60.0f));
        const float top = stern::solidTop(onPile.x, onPile.z);
        std::snprintf(buf, sizeof(buf), "pile top y=%.2f, local datum y=%.2f", top, onPile.y - 2.0f);
        check("stern: pile top above the datum", top > onPile.y && top < onPile.y + 7.0f, buf);
        check("stern: inside the pile", insideHull(onPile), "point 2 m above the local datum");
        check("stern: above the pile is free", !insideHull(abovePile), "point 9 m above the local datum");
        glm::vec3 sn(0.0f);
        const glm::vec3 rayOrigin = stern::worldFromLocal(glm::vec3(0.0f, 30.0f, 60.0f));
        const float tSternRay = raycast(rayOrigin, glm::vec3(0.0f, -1.0f, 0.0f), 40.0f, &sn);
        std::snprintf(buf, sizeof(buf), "t=%.2f expected %.2f n.y=%.2f", tSternRay,
                      rayOrigin.y - top, sn.y);
        check("stern: ray down onto the pile", tSternRay > 0.0f && std::fabs(tSternRay - (rayOrigin.y - top)) < 0.35f &&
                                                   sn.y > 0.8f, buf);
    }
    // W3 interiors: registered carved rooms must be open space for the capsule
    if (!g_carved.empty()) {
        const CarvedRoom& r = g_carved[0];
        const glm::vec3 centre = 0.5f * (r.lo + r.hi);
        check("room: centre is not hull", !insideHull(centre), "registered room centre");
        glm::vec3 rp = centre;
        glm::vec3 rv(0.0f);
        const bool roomPushed = resolveCapsule(rp, rv, 0.6f, 2.1f, 0.35f, 1.0f / 120.0f);
        std::snprintf(buf, sizeof(buf), "%d room(s) registered, pushed=%d", (int)g_carved.size(),
                      (int)roomPushed);
        check("room: capsule not ejected", !roomPushed, buf);
        check("room: portal column open", !insideHull(r.main.quad + r.main.n * r.main.interiorSign * 1.0f),
              "1 m inside the portal quad");
        const float roomGround = groundHeight(centre);
        std::snprintf(buf, sizeof(buf), "ground inside=%.2f box bottom=%.2f", roomGround, r.lo.y);
        check("room: ground is the floor", std::fabs(roomGround - (r.lo.y + kRoomFloorLift)) < 0.01f, buf);
    }
    logger::info("[collision] self-test done: %d passed, %d failed", passed, failed);
}

float sedimentAt(float x,float z) {
    const float raw=deformation::heightAt(x,z);
    return std::max(raw,break_plant::siltTop(x,z,raw-.23f));
}

void debugOnce() {
    if (g_checked) return;
    g_checked = true;
    const char* env = std::getenv("TITANIC_COLLISION_DEBUG");
    if (!env || env[0] == 0 || env[0] == '0') return;
    selfTest();
}

}  // namespace

// ===========================================================================
// public API
// ===========================================================================
float groundHeight(float x, float z) {
    const float sediment = sedimentAt(x,z);
    float wreck = walkTopAt(x, z);
    if (sternCollisionEnabled()) {
        const float sternTop = stern::solidTop(x, z);
        if (sternTop > wreck) wreck = sternTop;
    }
    return wreck > sediment ? wreck : sediment;
}

bool resolveCapsule(glm::vec3& position, glm::vec3& velocity, float radius, float height,
                    float stepHeight, float dt) {
    debugOnce();
    (void)dt;   // the caller substeps at 120 Hz; no extra integration is needed here
    const float r = std::max(0.05f, radius);
    const float h = std::max(height, 2.0f * r + 0.02f);
    bool pushed = false;

    // --- 1) keep the feet on top of the sediment (deformation included) ------------
    // Skipped inside a carved room: the sediment surface is outside the hull there.
    if (!pointCarved(position)) {
        const float sediment = sedimentAt(position.x, position.z);
        if (position.y < sediment) {
            position.y = sediment;
            if (velocity.y < 0.0f) velocity.y = 0.0f;
            pushed = true;
        }
    }

    // Keep the capsule on the cabin side of a wall before evaluating the
    // hull's enclosing solid. Furniture uses the same axes as the meshes.
    if(!g_carved.empty() && manifest::resolveFixtures(position,velocity,r,h))pushed=true;

    // --- 2) push the capsule out of the wreck, preserving tangential velocity ------
    constexpr int kSamples = 3;
    for (int iter = 0; iter < 8; ++iter) {
        float worst = 0.0f;
        glm::vec3 worstNormal(0.0f, 1.0f, 0.0f);
        for (int i = 0; i < kSamples; ++i) {
            const float y = position.y + r + (h - 2.0f * r) * (float)i / (float)(kSamples - 1);
            const glm::vec3 sample(position.x, y, position.z);
            const auto gear=well::contact(sample);
            if(gear.inside+r>worst) {
                worst=gear.inside+r;
                worstNormal=gear.normal;
            }
            if (pointCarved(sample)) continue;   // inside a W3 room: open space, no hull push
            const Sd sd = hullSd(sample);
            const float penetration = r + sd.d;      // sd < 0 outside: distance = -sd
            if (penetration > worst) {
                worst = penetration;
                worstNormal = sd.n;
            }
        }
        if (worst <= kEps) break;

        // stepping up: a horizontal contact with a walkable surface <= stepHeight ahead
        if (std::fabs(worstNormal.y) < 0.5f && stepHeight > 0.0f) {
            const glm::vec3 probe(position.x - worstNormal.x * (r + 0.25f), 0.0f,
                                  position.z - worstNormal.z * (r + 0.25f));
            const float top = walkTopAt(probe.x, probe.z);
            const float rise = top - position.y;
            if (rise > 0.02f && rise <= stepHeight + 0.02f) {
                position.y = top + 0.005f;
                if (velocity.y < 0.0f) velocity.y = 0.0f;
                pushed = true;
                continue;
            }
        }

        const float push = std::min(worst, kMaxPush);
        position += worstNormal * push;
        const float vn = glm::dot(velocity, worstNormal);
        if (vn < 0.0f) velocity -= worstNormal * vn;
        pushed = true;
    }

    // --- 2b) the W5 stern wreck: one coarse solid (pile top + plan + tear faces) -------
    if (sternCollisionEnabled()) {
        for (int iter = 0; iter < 6; ++iter) {
            float worst = 0.0f;
            glm::vec3 worstNormal(0.0f, 1.0f, 0.0f);
            for (int i = 0; i < kSamples; ++i) {
                const float y = position.y + r + (h - 2.0f * r) * (float)i / (float)(kSamples - 1);
                glm::vec3 n(0.0f, 1.0f, 0.0f);
                const float sd = stern::signedDistance(glm::vec3(position.x, y, position.z), &n);
                const float penetration = r + sd;
                if (penetration > worst) {
                    worst = penetration;
                    worstNormal = n;
                }
            }
            if (worst <= kEps) break;
            const float push = std::min(worst, kMaxPush);
            position += worstNormal * push;
            const float vn = glm::dot(velocity, worstNormal);
            if (vn < 0.0f) velocity -= worstNormal * vn;
            pushed = true;
        }
    }

    // --- 2c) carved W3 rooms: the room floor stops the capsule ---------------------
    // Without this the capsule would sink out of the carved volume and be ejected upwards
    // by the hull solid underneath the floor. Room walls stay non-collidable (W3 scope).
    for (const CarvedRoom& room : g_carved) {
        if (!room.enabled || !room.main.hasFloor) continue;
        if (position.x < room.lo.x || position.x > room.hi.x) continue;
        if (position.z < room.lo.z || position.z > room.hi.z) continue;
        if (position.y < room.floorY && position.y > room.floorY - 2.5f) {
            position.y = room.floorY;
            if (velocity.y < 0.0f) velocity.y = 0.0f;
            pushed = true;
        }
    }

    // --- 3) safety: still buried inside? lift to the walkable top surface ------------
    // (W2 has no accessible interior yet; revisit when the W3 hull openings are carved.)
    {
        const bool inRoom = pointCarved(position);
        const bool feetInside = !inRoom && insideHull(position);
        const bool midInside = !inRoom && !pointCarved(glm::vec3(position.x, position.y + 0.5f * h, position.z)) &&
                               hullSd(glm::vec3(position.x, position.y + 0.5f * h, position.z)).d > 0.0f;
        if (feetInside || midInside) {
            float top = walkTopAt(position.x, position.z);
            if (sternCollisionEnabled()) top = std::max(top, stern::solidTop(position.x, position.z));
            if (top > position.y) {
                position.y = top + 0.01f;
                if (velocity.y < 0.0f) velocity.y = 0.0f;
                pushed = true;
            }
        }
    }

    // --- 4) final sediment clamp (the push-out may have moved us sideways) ---------
    if (!pointCarved(position)) {
        const float sediment = sedimentAt(position.x, position.z);
        if (position.y < sediment) {
            position.y = sediment;
            if (velocity.y < 0.0f) velocity.y = 0.0f;
            pushed = true;
        }
    }
    return pushed;
}

bool roomFloorAt(const glm::vec3& p,float& floor) {
    floor=carvedFloorAt(p);
    return floor>-1.0e8f;
}

bool insideHull(const glm::vec3& point) {
    debugOnce();
    if(well::contact(point).inside>0.f)return true;
    if (pointCarved(point)) return false;   // W3 interiors are open space, not hull solid
    if (hullSd(point).d > 0.0f) return true;
    // 2 cm skin: the stern's pile top is returned by solidTop() from an iterative local
    // inversion, so a point standing exactly on the surface must not count as inside (that
    // would make the recovery safety net creep the capsule upwards every frame).
    return sternCollisionEnabled() && stern::signedDistance(point, nullptr) > 0.02f;
}

float raycast(const glm::vec3& origin, const glm::vec3& dir, float maxDist, glm::vec3* outNormal) {
    debugOnce();
    if (maxDist <= 0.0f) return 0.0f;
    const float len = glm::length(dir);
    if (len < 1e-6f) return 0.0f;
    const glm::vec3 d = dir / len;

    // Short interaction rays stay in their actual interior. A ray cannot
    // pass from one carved room into steel, or across a deck unnoticed.
    float tRoom=0.f;
    glm::vec3 nRoom(0,1,0);
    if(!g_carved.empty()) {
        tRoom=manifest::furnitureRay(origin,d,maxDist,nRoom);
        if(pointCarved(origin)) {
            for(float t=0.f;;t=std::min(t+.049f,maxDist)) {
                const glm::vec3 p=origin+d*t;
                float floor;
                if ((roomFloorAt(p,floor) && p.y<floor) ||
                    (!pointCarved(p) && hullSd(p).d>0.f)) {
                    if(!tRoom || t<tRoom){tRoom=std::max(.0001f,t);nRoom=-d;}
                    break;
                }
                if(t>=maxDist || (tRoom>0 && t>=tRoom))break;
            }
        }
    }
    // --- hull: sphere-trace the union signed distance -----------------------------
    // From inside a carved W3 room the hull solid is open space (the room shell is not
    // collidable yet), so only the stern and the sediment can be hit.
    float tHull = -1.0f;
    glm::vec3 nHull(0.0f, 1.0f, 0.0f);
    if (!pointCarved(origin)) {
        float t = 0.0f;
        for (int i = 0; i < 192; ++i) {
            const glm::vec3 p = origin + d * t;
            if(pointCarved(p)) {
                t+=.055f;
                if(t>maxDist)break;
                continue;
            }
            const Sd sd = hullSd(p);
            if (sd.d > -2e-3f) {          // touching / inside: that is the hit
                tHull = t;
                nHull = sd.n;
                break;
            }
            t += std::max(0.03f, -sd.d * 0.9f);
            if (t > maxDist) break;
        }
    }

    // --- W5 stern: same sphere trace against the coarse stern solid -----------------
    float tStern = -1.0f;
    glm::vec3 nStern(0.0f, 1.0f, 0.0f);
    if (sternCollisionEnabled()) {
        float t = 0.0f;
        for (int i = 0; i < 160; ++i) {
            glm::vec3 n(0.0f, 1.0f, 0.0f);
            const float sd = stern::signedDistance(origin + d * t, &n);
            if (sd > -2e-3f) {
                tStern = t;
                nStern = n;
                break;
            }
            t += std::max(0.03f, -sd * 0.9f);
            if (t > maxDist) break;
        }
    }

    // --- sediment: march the height field, then bisect ---------------------------
    float tGround = -1.0f;
    glm::vec3 nGround(0.0f, 1.0f, 0.0f);
    {
        float prev = 0.0f;
        float t = 0.0f;
        for (int i = 0; i < 512; ++i) {
            const glm::vec3 p = origin + d * t;
            if(pointCarved(p)) {
                prev=t;t+=.12f;
                if(t>maxDist)break;
                continue;
            }
            const float gap = p.y - sedimentAt(p.x, p.z);
            if (gap <= 0.0f) {
                float lo = prev, hi = t;
                for (int b = 0; b < 14; ++b) {
                    const float mid = 0.5f * (lo + hi);
                    const glm::vec3 q = origin + d * mid;
                    if (q.y - sedimentAt(q.x, q.z) <= 0.0f) hi = mid; else lo = mid;
                }
                tGround = hi;
                const glm::vec3 q = origin + d * tGround;
                const float e = 0.25f;
                const float hl = sedimentAt(q.x - e, q.z);
                const float hr = sedimentAt(q.x + e, q.z);
                const float hd = sedimentAt(q.x, q.z - e);
                const float hu = sedimentAt(q.x, q.z + e);
                nGround = glm::normalize(glm::vec3(hl - hr, 2.0f * e, hd - hu));
                break;
            }
            prev = t;
            t += std::min(1.5f, std::max(0.06f, gap * 0.6f));
            if (t > maxDist) break;
        }
    }

    float tHit = -1.0f;
    glm::vec3 nHit(0.0f, 1.0f, 0.0f);
    auto consider = [&](float t, const glm::vec3& n) {
        if (t > 0.0f && (tHit < 0.0f || t < tHit)) {
            tHit = t;
            nHit = n;
        }
    };
    glm::vec3 normal;
    const float tGear=well::ray(origin,d,maxDist,normal);
    if(tGear>0.f)consider(tGear,normal);
    consider(tRoom,nRoom);
    consider(tHull, nHull);
    consider(tStern, nStern);
    consider(tGround, nGround);
    if (tHit < 0.0f || tHit > maxDist) return 0.0f;   // nothing within maxDist
    if (outNormal) *outNormal = nHit;
    return tHit;
}

// ===========================================================================
// W3 interiors: carved rooms
// ===========================================================================
void addCarvedRoom(const glm::vec3& boundsMin, const glm::vec3& boundsMax, const glm::vec4 portal[4],
                   bool enabled) {
    CarvedRoom r;
    r.lo = glm::min(boundsMin, boundsMax);
    r.hi = glm::max(boundsMin, boundsMax);
    r.floorY = r.lo.y + kRoomFloorLift;
    r.enabled = enabled;
    r.main=makePassage(r.lo,r.hi,portal);
    g_carved.push_back(r);
}

void addCarvedRoom(const Room& room) {
    addCarvedRoom(room.boundsMin,room.boundsMax,room.portal);
    auto& r=g_carved.back();
    for(const auto& extra:room.otherPortals)
        r.extra.push_back(makePassage(r.lo,r.hi,extra.data()));
}

void clearCarvedRooms() { g_carved.clear(); manifest::setDoorContact(0.f); }

float groundHeight(const glm::vec3& feet) {
    const float room = carvedFloorAt(feet);
    if (room > -1.0e8f) return room;
    return groundHeight(feet.x, feet.z);
}

}  // namespace collision
