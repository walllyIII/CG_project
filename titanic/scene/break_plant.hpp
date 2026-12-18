#pragma once
#include "scene/mesh_data.hpp"
#include <array>

namespace break_plant {
// Shared metres and axes for the mesh, the camera probe and the player collision.
// Each +Z axis points out of the aperture, away from the rest of the hull.
struct Boiler {
    glm::vec3 face;
    float yaw, roll;
    uint32_t seed;
    glm::vec3 axis() const {
        const float a = glm::radians(yaw);
        return {std::sin(a),0,std::cos(a)};
    }
};
inline const std::array<Boiler,3> boilers{{
    {{-5.97f,5.47f,143.48f}, -9.f, -15.f, 122u},
    {{-.12f,5.14f,145.26f}, 5.f, 6.f, 228u},
    {{5.64f,4.77f,144.18f}, 9.f, 26.f, 367u}
}};

struct Contact {
    float inside;
    glm::vec3 normal;
};
Contact contact(glm::vec3 point);
float siltTop(float x, float z, float bed);
// Underwater micro-detail is visible only on close inspection.
// Separate enter/leave distances avoid toggling the shadow cache on hover.
inline bool visibleDetail(glm::vec3 eye,bool wasVisible) {
    const glm::vec3 d=eye-glm::vec3(0,6.f,145.f);
    const float limit=wasVisible?23.f:20.f;
    return glm::dot(d,d)<limit*limit;
}
void append(MeshData& dst,MeshData* details=nullptr);
} // namespace break_plant
