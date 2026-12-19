#pragma once
#include "scene/mesh_data.hpp"
#include "engine/math.hpp"
#include <array>

// =============================================================================
// W2 / M3 - first-person ADS-12 "EXOSUIT" gear.
//
// Everything here is built in CAMERA space: origin = the pilot's eye, +X right,
// +Y up, -Z forward (view direction), metres.  The App draws the returned meshes
// with the camera-to-world matrix, so the gear rides with the head; the camera near
// plane is 0.05 m, so the closest geometry sits at ~0.10 m and the visor frame works
// as the helmet aperture vignette (dark border / corners, plus the top edge of the
// chest console at the bottom of the frame).
//
// The helmet, jet and shoulder form the stationary part. The three
// hydraulic sections, wrist and fingers move as separate rigid links.
// =============================================================================
namespace ads_gear {

// Helmet, left arm and fixed portion of the right arm.
MeshData build();

// Dark visor aperture around the frame, brow, chin guard and the top edge of the
// chest instrument panel (with a few physical details, no HUD text - the HUD is 2D).
MeshData buildHelmetFrame();

// Left arm: shoulder/upper arm/forearm armour + hand-held floodlight / water-jet tool.
MeshData buildLeftArm();
glm::vec3 nozzle();   // jet origin in the pilot's camera frame

enum Joint { Sleeve, Piston, Shaft, Wrist, Finger0, Finger1, Finger2, JointCount };
using Actuators=std::array<glm::mat4,JointCount>;
std::array<MeshData,JointCount> manipulator();
inline constexpr glm::vec3 parked{.354f,-.257f,-.896f};
Actuators reach(glm::vec3 tip,float grip);

}  // namespace ads_gear
