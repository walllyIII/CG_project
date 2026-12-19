#pragma once
#include "scene/mesh_data.hpp"

// M1-D: the layered forward superstructure of the bow piece (v2 section 5.3-D).
//   * bridge-front bulkhead at s = kSuperstructureS0: C-tier wall with doorways, real
//     B-deck balcony windows, the A-deck enclosed promenade band (steel mullions/sills
//     left, glass gone, genuine recessed openings) and the boat-deck coaming; a ladder
//     and the two bridge-wing platforms
//   * side walls s = kSuperstructureS0..kBreakS, stepped inboard per tier so the
//     silhouette shows the deck bands of a liner: C deck portholes, B-deck square
//     windows, recessed and locally buckled A-deck promenade, damaged frames,
//     cables, boat-deck coaming + open railing
//   * cambered boat-deck plate with three real elliptical funnel openings (7.4 x 4.9 m):
//     raised collar ring, 1.7 m dark shaft (kVoid) and torn, rolled-up rim flaps
//   * six Welin davit pairs (some swung out, two empty sockets, one bent) that break the
//     top silhouette, plus the boat-deck railing with broken runs
//   * the isolated telemotor pedestal + wheel, the compass-platform stub and the
//     collapsed officers' quarters / Marconi-room roof (sunken plates, dark torn
//     opening, bent beams)
// Everything is baked in world space via hull::shape, every face points outward.
namespace superstructure {
MeshData build(MeshData* crust=nullptr);
}
