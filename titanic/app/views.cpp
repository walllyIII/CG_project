#include "app/views.hpp"

#include <cmath>

// Camera presets. World: metres, Y up, the bow points to -Z and the hull runs aft
// toward +Z. Stem head at (0, 12, -6); the sediment stands about y = 5 around the
// buried forefoot. yaw 0 looks down -Z (north), yaw 180 looks at the bow from ahead.
// Layout of the presets:
//   0 original approach, ~20 m from the stem. 27 stand-off arc at 45 m.
//   1 bow approach            2 stem + anchor          3 anchor / backscatter demo
//   4 forecastle deck         5 hull plating close-up
//   6 well deck / fallen mast 7 boat deck / davits     8 torn break
//   9 the DSV ARGONAUT overhead (proves the vehicle is visible geometry)
namespace {

constexpr float kLampsOut = 0.85f;  // survey lamps on the ROV arms
constexpr float kHelmetOffset = 0.16f;  // default helmet rig, B extends to 0.85 m
constexpr float kLampsIn = 0.12f;    // lamps pulled in beside the lens (backscatter demo)

ViewPose makeView(const char* name, const glm::vec3& position, const glm::vec3& aim, float lightSeparation) {
    ViewPose pose;
    pose.position = position;
    const glm::vec3 d = aim - position;
    const float horizontal = std::sqrt(d.x * d.x + d.z * d.z);
    float yaw = std::atan2(d.x, -d.z) * kRadToDeg;
    if (yaw < 0.0f) yaw += 360.0f;
    pose.yawDeg = yaw;
    pose.pitchDeg = std::atan2(d.y, horizontal) * kRadToDeg;
    pose.lightSeparation = lightSeparation;
    pose.name = name;
    return pose;
}

float smoothstep01(float t) {
    t = clampf(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

template <typename T>
T catmullRom(const T& p0, const T& p1, const T& p2, const T& p3, float t) {
    const float t2 = t * t;
    const float t3 = t2 * t;
    return 0.5f * ((2.0f * p1) + (-p0 + p2) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                   (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3);
}

}  // namespace

ViewPose fixedView(int index) {
    switch (index) {
        case kStandOffShot: return standOffPose(0.f);
        case kRelicShot: return relicTourPose(0.f);
        case kKeelShot: return keelTourPose(0.f);
        case 0:
            // Keep this historic view in the descent path and on the 1 key.
            return makeView("near survey", glm::vec3(12.0f, 15.0f, -22.0f), glm::vec3(0.0f, 10.5f, -2.0f),
                            kHelmetOffset);
        case 1:
            // The classic three-quarter view of the bow.
            return makeView("bow approach", glm::vec3(3.2f, 12.8f, -13.5f), glm::vec3(0.0f, 11.0f, -5.0f),
                            kHelmetOffset);
        case 2:
            // From down on the mud: the stem towering overhead, the starboard anchor in its hawse pipe.
            return makeView("stem + anchor", glm::vec3(5.5f, 7.6f, -9.5f), glm::vec3(1.2f, 9.2f, -1.0f),
                            kHelmetOffset);
        case 3:
            // Close on the starboard bower anchor. Lamps beside the lens: press B to swing them
            // out on their outriggers and watch the backscatter clear.
            return makeView("anchor / backscatter", glm::vec3(6.8f, 9.6f, -0.6f), glm::vec3(3.1f, 8.6f, 2.6f),
                            kLampsIn);
        case 4:
            // Over the stem head, looking aft along the forecastle deck.
            return makeView("forecastle deck", glm::vec3(-2.6f, 15.6f, -9.5f), glm::vec3(0.5f, 11.6f, 7.0f),
                            kHelmetOffset);
        case 5:
            // Working range on the starboard shell plating: strakes, sidelights, rusticles.
            return makeView("hull plating", glm::vec3(8.2f, 9.2f, 8.0f), glm::vec3(5.3f, 8.8f, 10.5f),
                            kHelmetOffset);
        case 6:
            // Well deck: the notch between forecastle and superstructure, the fallen foremast
            // with its crow's nest, the cargo hatches and the two derrick pairs.
            return makeView("well deck / foremast", glm::vec3(-6.5f, 19.0f, 26.0f), glm::vec3(0.5f, 10.8f, 52.0f),
                            kHelmetOffset);
        case 7:
            // Boat deck: the A-deck promenade window band below, davits and funnel openings above.
            return makeView("boat deck / davits", glm::vec3(19.0f, 27.0f, 62.0f), glm::vec3(0.0f, 20.0f, 96.0f),
                            kHelmetOffset);
        case 8:
            // The torn break, seen from aft: the cross-section of decks, exposed frames and
            // peeled plating. The camera sits outside the ship looking forward into the tear.
            return makeView("torn break", glm::vec3(12.0f, 12.0f, 164.0f), glm::vec3(0.0f, 13.0f, 146.0f),
                            kHelmetOffset);
        case 9:
            // Almost straight up at the DSV ARGONAUT hanging above: 3 m sphere, viewports,
            // thrusters, lamps and the umbilical disappearing into the dark.
            return makeView("DSV ARGONAUT", glm::vec3(5.0f, 7.0f, -17.0f), glm::vec3(2.0f, 22.0f, -9.0f),
                            kLampsIn);
        case 10:
            // Side profile of the layered superstructure: the 4 horizontal bands, the promenade
            // window rhythm, boat deck edge and davit silhouette (the "4 layers at 25 m" shot).
            return makeView("superstructure profile", glm::vec3(34.0f, 17.0f, 66.0f), glm::vec3(0.0f, 15.0f, 82.0f),
                            kHelmetOffset);
        case 11:
            // Over the boat deck looking forward: funnel openings, davits, telemotor.
            return makeView("boat deck top", glm::vec3(16.0f, 26.0f, 96.0f), glm::vec3(0.0f, 21.0f, 112.0f),
                            kHelmetOffset);
        case 12:
            // W2 ADS first-person: standing on the sediment beside the bow, both gauntlets
            // and the helmet aperture in frame (the exit-criteria "first-person arms" shot).
            return makeView("ADS walk / seabed", glm::vec3(11.8f, 1.1f, -24.0f), glm::vec3(10.2f, 0.0f, -26.8f),
                            kHelmetOffset);
        case 14:
            // W2 deformation check: looking down at the pre-dug silt craters (TITANIC_DIG=1).
            return makeView("ADS dig test", glm::vec3(11.4f, 2.6f, -22.6f), glm::vec3(11.3f, -0.2f, -26.2f),
                            kHelmetOffset);
        case 13:
            // W2 ADS first-person: swimming beside the starboard plating, hand lamp on the
            // rivets, thrusters idling (natural-light + helmet-lamp close work).
            return makeView("ADS swim / hull", glm::vec3(17.0f, 8.6f, 2.0f), glm::vec3(6.0f, 8.2f, 9.0f),
                            kHelmetOffset);
        case 15:
            return makeView("wildcats", {3.950f,14.150f,4.350f}, {0.600f,12.330f,10.800f}, kLampsOut);
        case 16:
            return makeView("cable run", {2.300f,13.120f,-0.120f}, {2.000f,12.400f,6.000f}, kLampsOut);
        case 17:
            return makeView("deck survey", {-4.950f,16.600f,-8.000f}, {0.000f,11.900f,9.800f}, kLampsOut);
        case 18:
            return makeView("bower anchor", {8.300f,8.400f,1.900f}, {2.480f,8.390f,2.800f}, kLampsOut);
        case 19:
            return makeView("strake profile", {13.300f,9.200f,-10.900f}, {1.200f,8.830f,2.800f}, kLampsOut);
        case 20:
            return makeView("sidelights", {9.900f,10.100f,15.800f}, {4.100f,9.500f,7.800f}, kLampsOut);
        case 21:
            return makeView("cargo hold", {1.450f,0.840f,43.150f}, {0.300f,-0.850f,48.300f}, kLampsOut);
        case 22:
            return makeView("staircase", {2.72f,19.52f,83.74f}, {-.26f,19.34f,80.16f}, kLampsOut);
        case 23:
            return makeView("boiler catwalk", {-0.530f,14.230f,97.770f}, {0.220f,12.540f,105.100f}, kLampsOut);
        case 25:
            return makeView("B-64 stateroom", {11.535f,15.808f,114.581f},{7.32f,15.245f,115.55f},kLampsOut);
        case 26:
            return makeView("B-64 manifest", {1.10f,6.91f,149.15f},{.32f,6.51f,145.83f},kLampsOut);
        case 24:
            return makeView("radio bench", {1.370f,22.370f,132.570f}, {1.450f,22.320f,134.210f}, kLampsOut);
        default:
            return fixedView(1);
    }
}

ViewPose standOffPose(float u) {
    // Maintain the full 3D range, including the height excursion. A periodic
    // azimuth and elevation give continuous velocity through the loop seam.
    const float phase = 2.f*kPi*u;
    const float elevation = 3.8f*std::sin(phase);
    const float azimuth = (34.f - 13.f*std::cos(phase))*kDegToRad;
    const float horizontal = std::sqrt(45.f*45.f - elevation*elevation);
    const glm::vec3 stem(0.f, 12.f, -6.f);
    const glm::vec3 radial(horizontal*std::sin(azimuth), elevation, -horizontal*std::cos(azimuth));
    return makeView("bow at 45 m", stem+radial, {2.f,10.15f,3.f}, kLampsOut);
}

ViewPose recordPathPose(float u) {
    // Descent out of the dark -> bow approach -> stem -> up and over the forecastle.
    // Catmull-Rom through five keys, eased so the vehicle starts and ends at rest.
    const ViewPose far = fixedView(0);
    const ViewPose bowApproach = fixedView(1);
    const ViewPose stem = fixedView(2);
    const ViewPose deck = fixedView(4);
    const ViewPose keys[5] = {
        makeView("record", glm::vec3(7.0f, 13.4f, -43.0f), glm::vec3(0.0f, 10.6f, -4.0f), kHelmetOffset),
        far,
        bowApproach,
        makeView("record", glm::vec3(1.9f, 13.3f, -9.6f), glm::vec3(0.0f, 11.7f, -4.6f), kHelmetOffset),
        deck,
    };
    (void)stem;
    const int segments = 4;
    const float t = smoothstep01(u) * (float)segments;
    const int segment = std::min(segments - 1, (int)t);
    const float s = t - (float)segment;

    const ViewPose& a = keys[segment > 0 ? segment - 1 : 0];
    const ViewPose& b = keys[segment];
    const ViewPose& c = keys[segment + 1];
    const ViewPose& d = keys[segment + 2 <= segments ? segment + 2 : segments];

    ViewPose out;
    out.position = catmullRom(a.position, b.position, c.position, d.position, s);
    out.yawDeg = catmullRom(a.yawDeg, b.yawDeg, c.yawDeg, d.yawDeg, s);
    out.pitchDeg = catmullRom(a.pitchDeg, b.pitchDeg, c.pitchDeg, d.pitchDeg, s);
    out.lightSeparation = kHelmetOffset;
    out.name = "record";
    return out;
}

ViewPose bowTourPose(int shot, float u) {
    struct Key { glm::vec3 from, aim; };
    static const Key shots[kSurveyShots][5] = {
        { // Out of the blue, then along the right-hand shell to the stockless bower.
            {{15.7f,9.5f,-14.3f},{.6f,9.6f,1.9f}},
            {{13.3f,9.2f,-10.9f},{1.2f,8.83f,2.8f}},
            {{11.4f,8.9f,-6.55f},{2.2f,8.55f,2.7f}},
            {{9.45f,8.5f,-2.15f},{2.67f,8.44f,2.7f}},
            {{8.3f,8.4f,1.9f},{2.48f,8.39f,2.8f}}
        },
        { // Sweep past the stem and rise above the rail.
            {{6.12f,9.92f,-13.65f},{.5f,10.18f,-2.8f}},
            {{4.25f,11.57f,-12.1f},{.2f,10.86f,-3.8f}},
            {{1.8f,13.62f,-10.63f},{.2f,11.47f,-1.1f}},
            {{-1.75f,15.44f,-8.78f},{.36f,11.91f,4.9f}},
            {{-4.9f,16.1f,-5.47f},{.41f,11.84f,8.47f}}
        },
        { // Follow the starboard chain just clear of the crane and the brakes.
            {{1.25f,15.53f,-4.7f},{.42f,11.72f,2.65f}},
            {{1.73f,14.34f,-1.78f},{.95f,12.11f,4.95f}},
            {{2.62f,13.56f,1.87f},{1.69f,12.29f,8.45f}},
            {{3.74f,14.06f,4.25f},{.69f,12.33f,10.8f}},
            {{3.38f,13.49f,5.99f},{1.45f,12.19f,9.8f}}
        }
    };
    const auto& k=shots[shot>=1 && shot<=kSurveyShots ? shot-1 : 0];
    float t=4.f*(.82f*clampf(u,0,1)+.18f*smoothstep01(u));
    int i=t>=4.f?3:static_cast<int>(t);
    t-=i;
    const Key &a=k[i>0?i-1:0], &b=k[i], &c=k[i+1], &d=k[i<3?i+2:4];
    return makeView("survey",catmullRom(a.from,b.from,c.from,d.from,t),
                    catmullRom(a.aim,b.aim,c.aim,d.aim,t),kLampsOut);
}


// Fly down from port, skim across the cable shadow and approach
// the open firebox obliquely. Aim points are interpolated in world space,
// avoiding any 0/360 degree wrap on the cross-over.
ViewPose fractureTourPose(float u) {
    struct Key { glm::vec3 eye, aim; };
    static const Key k[] = {
        {{-9.28f,11.52f,161.48f},{-2.12f,8.24f,144.42f}},
        {{-7.17f,10.01f,158.64f},{-1.89f,7.58f,144.60f}},
        {{-5.05f, 8.55f,155.85f},{-1.17f,6.96f,144.93f}},
        {{-3.26f, 7.44f,153.28f},{ -.50f,6.18f,145.26f}},
        {{-1.22f, 6.61f,150.92f},{ -.40f,5.88f,145.43f}},
        {{  .58f, 5.94f,149.28f},{ -.71f,5.54f,145.48f}},
        {{ 1.26f, 5.53f,148.47f},{-1.08f,5.43f,145.43f}},
    };
    u=clampf(u,0.f,1.f);
    float t=6.f*(.80f*u+.20f*smoothstep01(u));
    const int i=std::min(static_cast<int>(t),5);
    t-=i;
    const auto &a=k[std::max(i-1,0)], &b=k[i], &c=k[i+1], &d=k[std::min(i+2,6)];
    return makeView("fracture",catmullRom(a.eye,b.eye,c.eye,d.eye,t),
                    catmullRom(a.aim,b.aim,c.aim,d.aim,t),kLampsOut);
}


// One continuous ROV pass, over the damaged promenade and across the
// threshold into B-64. World-space aim points avoid yaw discontinuities.
ViewPose promenadeTourPose(float u) {
    struct Key { glm::vec3 eye,aim; };
    static const Key k[] = {
        {{21.25f,16.64f,74.1f}, {12.25f,17.16f,78.85f}},
        {{18.53f,17.22f,78.2f}, {12.25f,17.55f,81.97f}},
        {{16.86f,17.72f,82.0f}, {12.15f,17.63f,86.38f}},
        {{16.33f,17.64f,86.7f}, {12.11f,17.26f,92.26f}},
        {{16.59f,17.05f,92.1f}, {12.02f,16.66f,98.21f}},
        {{17.38f,16.61f,97.3f}, {12.12f,16.44f,103.42f}},
        {{18.53f,16.22f,102.6f},{12.36f,15.84f,110.56f}},
        {{19.15f,16.06f,107.9f},{12.20f,15.69f,114.90f}},
        {{17.83f,15.97f,112.4f},{11.42f,15.61f,115.28f}},
        {{15.41f,15.84f,114.85f},{9.55f,15.47f,115.28f}},
        {{12.30f,15.73f,115.37f},{7.32f,15.28f,115.72f}},
        {{9.89f,15.59f,114.57f},{7.41f,15.29f,115.53f}},
        {{8.42f,15.73f,114.78f},{7.29f,15.45f,114.87f}}
    };
    constexpr int last=int(sizeof(k)/sizeof(k[0]))-1;
    u=clampf(u,0.f,1.f);
    const float scaled=last*(.78f*u+.22f*smoothstep01(u));
    const int i=std::min(int(scaled),last-1);
    const float t=scaled-i;
    const auto &a=k[std::max(0,i-1)], &b=k[i], &c=k[i+1], &d=k[std::min(i+2,last)];
    return makeView("starboard promenade",catmullRom(a.eye,b.eye,c.eye,d.eye,t),
                    catmullRom(a.aim,b.aim,c.aim,d.aim,t),kLampsOut);
}

// Follow a torn section from the seabed to the open promenade and
// then cross the crushed edge of the boat deck. No intermediate cuts.
ViewPose riftTourPose(float u) {
    struct Key { glm::vec3 eye,aim; };
    static const Key k[]={
        {{30.320f,3.210f,122.850f},{25.720f,1.870f,127.570f}},
        {{29.180f,3.580f,124.580f},{24.570f,2.310f,128.320f}},
        {{28.210f,4.050f,126.470f},{21.970f,3.060f,130.730f}},
        {{27.950f,4.670f,128.550f},{20.430f,3.460f,131.650f}},
        {{26.760f,5.140f,130.420f},{19.570f,3.620f,131.340f}},
        {{25.030f,5.730f,132.070f},{18.770f,4.330f,131.830f}},
        {{23.290f,7.150f,133.290f},{16.310f,6.030f,130.840f}},
        {{22.200f,9.030f,133.620f},{13.690f,8.510f,129.830f}},
        {{21.620f,11.270f,132.990f},{13.120f,12.310f,129.360f}},
        {{21.410f,13.380f,131.660f},{12.640f,15.280f,129.850f}},
        {{20.420f,15.090f,130.010f},{12.200f,15.990f,130.670f}},
        {{18.610f,16.550f,128.990f},{11.640f,15.890f,131.710f}},
        {{16.560f,18.330f,127.780f},{11.030f,16.610f,130.690f}},
        {{14.530f,20.580f,127.260f},{8.950f,17.900f,128.680f}},
        {{12.600f,22.630f,127.030f},{6.950f,20.420f,126.160f}},
        {{10.840f,24.330f,126.820f},{4.230f,21.830f,123.030f}},
        {{9.090f,25.420f,126.210f},{0.960f,22.100f,121.050f}},
        {{7.360f,25.870f,125.160f},{-0.730f,21.990f,119.920f}},
        {{6.130f,25.950f,123.980f},{-1.240f,21.920f,119.370f}},
        {{5.350f,25.880f,123.320f},{-1.170f,21.810f,119.440f}}
    };
    constexpr int last=int(sizeof(k)/sizeof(k[0]))-1;
    u=clampf(u,0.f,1.f);
    const float scaled=last*(.86f*u+.14f*smoothstep01(u));
    const int i=std::min(int(scaled),last-1);
    const float t=scaled-i;
    const auto &a=k[std::max(0,i-1)], &b=k[i], &c=k[i+1], &d=k[std::min(i+2,last)];
    return makeView("fallen gallery",catmullRom(a.eye,b.eye,c.eye,d.eye,t),
                    catmullRom(a.aim,b.aim,c.aim,d.aim,t),kLampsOut);
}

namespace {
struct TrackingKey { glm::vec3 eye, aim; };

// Use physical targets to avoid interpolating wrapped headings. Knot
// spacing contracts for the close view at the end of each descent.
template <std::size_t N>
ViewPose trackingShot(float u, const char* name, const TrackingKey (&k)[N]) {
    constexpr int last=int(N)-1;
    u=clampf(u,0.f,1.f);
    float scaled=last*(.77f*u+.23f*smoothstep01(u));
    int i=std::min(int(scaled),last-1);
    float t=scaled-i;
    const auto &a=k[std::max(0,i-1)], &b=k[i], &c=k[i+1], &d=k[std::min(i+2,last)];
    return makeView(name,catmullRom(a.eye,b.eye,c.eye,d.eye,t),
                    catmullRom(a.aim,b.aim,c.aim,d.aim,t),kLampsOut);
}
} // namespace

ViewPose relicTourPose(float u) {
    static const TrackingKey k[]={
        {{18.970f,13.760f,135.340f},{11.910f,15.660f,130.550f}},
        {{17.600f,14.430f,134.120f},{11.310f,15.970f,130.230f}},
        {{16.330f,15.220f,132.670f},{11.240f,15.900f,130.090f}},
        {{15.430f,15.790f,131.170f},{11.360f,15.760f,129.790f}},
        {{14.920f,16.240f,129.780f},{11.830f,15.740f,128.880f}},
        {{14.870f,16.310f,128.320f},{12.140f,15.760f,127.690f}},
        {{14.920f,15.850f,126.900f},{12.200f,15.230f,126.010f}},
        {{15.230f,15.270f,125.380f},{12.250f,14.870f,123.720f}},
        {{15.870f,14.890f,123.510f},{12.360f,14.840f,120.990f}},
        {{16.780f,14.850f,121.500f},{12.470f,15.060f,117.850f}},
        {{17.240f,15.060f,119.330f},{12.150f,15.280f,115.630f}},
        {{16.980f,15.400f,117.470f},{11.620f,15.460f,115.170f}},
        {{15.940f,15.640f,116.170f},{10.570f,15.510f,115.120f}},
        {{14.600f,15.750f,115.530f},{9.060f,15.500f,115.270f}},
        {{13.310f,15.750f,115.340f},{8.310f,15.430f,115.580f}},
        {{12.090f,15.730f,115.240f},{7.490f,15.390f,115.970f}},
        {{11.210f,15.690f,115.030f},{7.450f,15.370f,116.220f}},
        {{10.480f,15.580f,114.640f},{7.510f,15.220f,116.010f}},
        {{9.880f,15.540f,114.350f},{7.410f,15.190f,115.450f}},
        {{9.500f,15.750f,114.330f},{7.190f,15.360f,114.870f}},
        {{9.210f,15.920f,114.460f},{7.060f,15.530f,114.470f}},
        {{8.940f,16.040f,114.660f},{7.040f,15.430f,114.480f}},
        {{8.670f,16.050f,114.860f},{7.190f,15.320f,114.720f}},
        {{8.460f,15.940f,114.980f},{7.280f,15.266f,114.820f}},
        {{8.310f,15.860f,114.980f},{7.280f,15.266f,114.820f}}
    };
    return trackingShot(u,"B-64 relic",k);
}

ViewPose keelTourPose(float u) {
    // Pass the winch, rise over the collapsed derrick and the three
    // load seats. Pivot around the mast and slip down No. 3 to the car.
    static const TrackingKey k[]={
        {{-4.250f,16.260f,29.620f},{-0.400f,10.920f,48.970f}},
        {{-4.660f,14.960f,30.330f},{-0.720f,10.730f,45.700f}},
        {{-4.820f,13.450f,31.200f},{-1.890f,10.090f,40.410f}},
        {{-4.520f,12.180f,32.360f},{-2.770f,9.670f,37.070f}},
        {{-3.820f,11.420f,33.270f},{-3.060f,9.750f,36.350f}},
        {{-2.840f,11.220f,33.840f},{-3.230f,9.690f,36.400f}},
        {{-1.990f,11.360f,34.270f},{-3.130f,9.780f,36.580f}},
        {{-1.460f,11.810f,34.760f},{-2.410f,9.950f,37.820f}},
        {{-1.120f,12.380f,35.480f},{-0.800f,10.480f,40.200f}},
        {{-0.720f,12.930f,36.710f},{-0.120f,10.760f,43.420f}},
        {{-0.250f,13.320f,38.210f},{-0.350f,11.180f,47.730f}},
        {{0.580f,13.610f,39.940f},{-0.600f,12.150f,51.740f}},
        {{1.660f,13.770f,41.530f},{-0.640f,13.860f,53.910f}},
        {{2.560f,14.070f,42.880f},{-1.000f,15.700f,54.770f}},
        {{3.040f,14.390f,43.970f},{-1.580f,16.160f,54.760f}},
        {{2.930f,14.340f,44.980f},{-1.730f,15.300f,54.130f}},
        {{2.550f,13.940f,45.870f},{-1.680f,13.230f,52.180f}},
        {{2.100f,13.300f,46.470f},{-1.540f,11.950f,51.350f}},
        {{1.640f,12.890f,46.940f},{-0.690f,10.310f,50.670f}},
        {{1.150f,12.510f,47.540f},{-0.370f,8.060f,49.750f}},
        {{0.720f,11.950f,48.130f},{-0.670f,5.810f,49.340f}},
        {{0.490f,11.070f,48.570f},{-1.040f,3.530f,49.180f}},
        {{0.400f,9.860f,48.830f},{-1.180f,2.220f,48.850f}},
        {{0.420f,8.470f,48.920f},{-1.080f,1.150f,48.320f}},
        {{0.620f,7.060f,48.970f},{-0.740f,0.410f,47.920f}},
        {{1.100f,5.830f,48.930f},{-0.440f,-0.180f,47.970f}},
        {{1.750f,4.520f,48.340f},{-0.170f,-0.480f,47.930f}},
        {{2.180f,3.290f,47.570f},{0.080f,-0.660f,47.990f}},
        {{2.280f,2.180f,46.670f},{0.070f,-0.780f,47.940f}},
        {{2.100f,1.200f,46.020f},{-0.080f,-0.810f,47.890f}},
        {{1.620f,0.500f,45.610f},{-0.100f,-0.920f,47.710f}},
        {{1.110f,0.100f,45.140f},{-0.130f,-0.930f,47.520f}},
        {{0.880f,-0.120f,44.860f},{-0.160f,-0.964f,47.380f}}
    };
    return trackingShot(u,"Foremast to cargo",k);
}

ViewPose cabinTourPose(int shot, float u) {
    struct Point { glm::vec3 eye, look; };
    static const Point path[kCabinLast-kCabinFirst+1][5] = {
        { // Descend alongside the cargo ladder, ending on the radiator.
            {{0.350f,5.800f,42.100f},{0.220f,-1.320f,47.150f}},
            {{0.670f,4.340f,42.160f},{0.100f,-1.080f,47.400f}},
            {{1.130f,2.200f,42.650f},{0.090f,-0.860f,47.720f}},
            {{1.530f,0.790f,43.650f},{0.300f,-0.780f,48.300f}},
            {{2.100f,0.270f,44.920f},{0.250f,-0.770f,48.110f}}
        },
        { // Drift down the starboard side of the well and approach the damaged dial.
            {{2.68f,20.96f,85.10f},{-.21f,19.29f,80.06f}},
            {{2.85f,20.11f,84.52f},{-.33f,19.28f,80.19f}},
            {{2.72f,19.52f,83.74f},{-.26f,19.34f,80.16f}},
            {{2.26f,19.81f,82.67f},{ .32f,19.87f,79.72f}},
            {{1.60f,20.23f,81.47f},{ .64f,20.18f,79.42f}}
        },
        { // Inspect the furnace doors from the aft firing bay.
            {{0.140f,9.910f,121.680f},{2.420f,9.220f,119.080f}},
            {{1.190f,9.540f,121.960f},{2.660f,9.160f,119.080f}},
            {{2.350f,9.180f,122.040f},{2.620f,9.140f,119.080f}},
            {{3.290f,8.980f,121.660f},{2.610f,9.150f,119.080f}},
            {{3.420f,9.130f,121.080f},{2.510f,9.060f,119.080f}}
        },
        { // Sweep from the wireless panel to the induction coil.
            {{0.050f,22.350f,131.140f},{1.750f,22.330f,134.150f}},
            {{0.680f,22.420f,131.550f},{1.810f,22.340f,134.150f}},
            {{1.620f,22.430f,131.970f},{1.820f,22.320f,134.280f}},
            {{2.320f,22.470f,132.310f},{1.740f,22.300f,134.320f}},
            {{2.940f,22.550f,132.690f},{1.710f,22.340f,134.340f}}
        },
        { // From the side breach, across the brass bed to the key tray.
            {{12.25f,15.826f,115.484f},{7.30f,15.250f,115.884f}},
            {{11.08f,15.676f,114.851f},{7.68f,15.232f,116.111f}},
            {{9.89f,15.594f,114.534f},{7.41f,15.294f,115.565f}},
            {{8.89f,15.814f,114.763f},{7.06f,15.554f,114.862f}},
            {{7.992f,15.665f,114.982f},{7.28f,15.290f,114.801f}}
        }
    };
    const auto& k=path[isCabinShot(shot) ? shot-kCabinFirst : 0];
    u=clampf(u,0.f,1.f);
    float t=4.f*(.73f*u+.27f*smoothstep01(u));
    int i=t>=4.f ? 3 : static_cast<int>(t);
    t-=i;
    const Point &a=k[i>0?i-1:0], &b=k[i], &c=k[i+1], &d=k[i<3?i+2:4];
    return makeView("cabin",catmullRom(a.eye,b.eye,c.eye,d.eye,t),
                    catmullRom(a.look,b.look,c.look,d.look,t),kLampsOut);
}

int tourSeconds(int shot) {
    switch(shot) {
        case kStandOffShot: return kStandOffSeconds;
        case kRelicShot: return kRelicSeconds;
        case kKeelShot: return kKeelSeconds;
        case kRiftShot: return kRiftSeconds;
        case kPromenadeShot: return kPromenadeSeconds;
        case kFractureShot: return kFractureSeconds;
        default: return isCabinShot(shot) ? kCabinSeconds : kSurveySeconds;
    }
}

ViewPose tourPose(int shot, float u) {
    switch(shot) {
        case kStandOffShot: return standOffPose(u);
        case kRelicShot: return relicTourPose(u);
        case kKeelShot: return keelTourPose(u);
        case kRiftShot: return riftTourPose(u);
        case kPromenadeShot: return promenadeTourPose(u);
        case kFractureShot: return fractureTourPose(u);
        default:
            if(isCabinShot(shot)) return cabinTourPose(shot,u);
            if(shot>=1 && shot<=kSurveyShots) return bowTourPose(shot,u);
            return recordPathPose(u);
    }
}
