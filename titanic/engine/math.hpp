#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtx/quaternion.hpp>
#include <cmath>
#include <algorithm>

constexpr float kPi = 3.14159265358979323846f;
constexpr float kDegToRad = kPi / 180.0f;
constexpr float kRadToDeg = 180.0f / kPi;

inline float clampf(float v, float lo, float hi) { return std::max(lo, std::min(hi, v)); }

// First-person camera. yaw: 0 looks down -Z, +yaw turns toward +X. pitch: +up.
struct Camera {
    glm::vec3 position{0.0f, 8.0f, -45.0f};
    float yaw = 0.0f;
    float pitch = 0.0f;
    float fovY = 55.0f * kDegToRad;
    float nearZ = 0.05f;
    float farZ = 500.0f;
    float roll = 0.0f;

    glm::vec3 forward() const {
        return glm::normalize(glm::vec3(
            std::sin(yaw) * std::cos(pitch),
            std::sin(pitch),
            -std::cos(yaw) * std::cos(pitch)));
    }
    glm::vec3 right() const {
        return glm::normalize(glm::cross(forward(), glm::vec3(0.0f, 1.0f, 0.0f)));
    }
    glm::vec3 up() const {
        return glm::normalize(glm::cross(right(), forward()));
    }
    glm::mat4 view() const {
        glm::vec3 f = forward();
        glm::mat4 v = glm::lookAt(position, position + f, glm::vec3(0.0f, 1.0f, 0.0f));
        if (std::abs(roll) > 1e-5f) {
            v = glm::rotate(glm::mat4(1.0f), -roll, glm::vec3(0.0f, 0.0f, 1.0f)) * v;
        }
        return v;
    }
    glm::mat4 proj(float aspect) const {
        return glm::perspective(fovY, aspect > 0.0001f ? aspect : 1.0f, nearZ, farZ);
    }
    glm::mat4 viewProj(float aspect) const { return proj(aspect) * view(); }
};
