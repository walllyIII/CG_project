#pragma once
#include "scene/mesh_data.hpp"
#include <vector>

// Metres, in world coordinates. The unbroken bulkheads around the five
// playable rooms and the projecting wing of the bridge stay in place.
namespace rift {
struct Opening {
    float side, first, last; // stations, measured from the stem
};
constexpr Opening starboard{1.f,129.7f,140.7f};
constexpr Opening port{-1.f,96.7f,103.3f};
inline Opening opening(float side) { return side>0.f ? starboard : port; }
float edgeInset(float side,float station);
float edgeWidth(float side,float station);
void cutEdge(MeshData& mesh,const std::vector<float>& rows,float side,MeshData* crust);
float sag(float x,float z);
float height(float originalY,float x,float z);
void settle(MeshData& mesh);
void appendPortTrim(MeshData& mesh,MeshData* crust);
void gallery(MeshData& mesh,Opening gap,MeshData* crust);
} // namespace rift
