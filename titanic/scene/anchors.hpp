#pragma once
#include "scene/geo.hpp"

namespace anchors {
// Two anchors stowed in the hawse pipes (port/starboard) + the centre anchor and
// a run of chain on the forecastle deck.
MeshData build();
geo::Frame bowerFrame(bool port);
}
