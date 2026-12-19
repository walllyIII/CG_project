#pragma once
#include "engine/math.hpp"
namespace manifest {
void setDoorContact(float t);
float furnitureRay(glm::vec3 origin,glm::vec3 dir,float range,glm::vec3& normal);
bool resolveFixtures(glm::vec3& feet,glm::vec3& velocity,float radius,float height);
}
