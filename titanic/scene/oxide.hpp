#pragma once
#include "scene/geo.hpp"

// Metres in the original upright frame. Fold the anchors onto the settled
// deck first, then grow the oxide downwards in world gravity.
namespace oxide {
void margin(MeshData* batch, geo::Rng& rng, glm::vec3 left, glm::vec3 right,
            glm::vec3 out, float width, float reach, bool torn=false);
void scuttle(MeshData* batch, geo::Rng& rng, const geo::Frame& frame, bool lost);
void seam(MeshData* batch, geo::Rng& rng, glm::vec3 low, glm::vec3 high,
          glm::vec3 out, float width);
} // namespace oxide
