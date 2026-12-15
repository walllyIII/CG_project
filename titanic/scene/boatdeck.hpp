#pragma once
#include "scene/mesh_data.hpp"

// M1-D (boat deck details, v2 section 5.3-D/E).
//   * the three funnel OPENINGS: torn/rolled edge rims sitting exactly on the
//     kFunnelHalfX x kFunnelHalfZ ellipse at kFunnelS[], an inward-facing steel skirt
//     tube going down 1.7 m and peeled plate flaps. The boat-deck plate (with its holes
//     cut) and the dark interior backing are built by scene/superstructure.cpp.
//   * 6 Welin davit pairs at kDavitS[]: double curved arms ~3.3 m, pedestals, some swung
//     out over the side, 2 empty sockets, one bent.
//   * the isolated telemotor pedestal + wheel near s = 140.5 and the compass-platform stub
//     nearby.
//   * the open boat-deck railing between davits (posts every 1.5 m, 2 rails) with broken
//     runs and sagging/collapsed ends.
// World space via hull::shape; every face points outward.
namespace boatdeck {
MeshData build();
}
