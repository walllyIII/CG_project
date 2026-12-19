#pragma once
#include "scene/geo.hpp"

namespace coachwork {
void carriage(MeshData& mesh,const geo::Frame& body,const geo::Frame& door);
void optic(MeshData& mesh,const geo::Frame& frame,bool intact);
void mail(MeshData& mesh,const geo::Frame& frame,float scale,float squash,unsigned seed);
}
