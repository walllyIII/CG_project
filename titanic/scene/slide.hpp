#pragma once
#include "scene/wreck_contact.hpp"

namespace slide {
MeshData build();
wreck_contact::Hit contact(glm::vec3 p);
// Local distance along, height above the lower flange and offset out.
glm::vec3 framePoint(int id,float along,float height,float offset=0.f);
}
