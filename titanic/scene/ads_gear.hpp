#pragma once
#include "scene/mesh_data.hpp"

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
// The three parts are separate so the App can sway them independently (spec 7.3:
// arms lag the view by ~0.1 s) - or just use build() for one merged DrawItem.
// All of it is plain suit material (surface_kind::kSteel); the only light-emitting
// surface is the hand-held lamp lens (surface_kind::kEmissive).
// =============================================================================
namespace ads_gear {

// Whole rig merged into one mesh (helmet frame + left arm + right arm), camera space.
MeshData build();

// Dark visor aperture around the frame, brow, chin guard and the top edge of the
// chest instrument panel (with a few physical details, no HUD text - the HUD is 2D).
MeshData buildHelmetFrame();

// Left arm: shoulder/upper arm/forearm armour + hand-held floodlight / water-jet tool.
MeshData buildLeftArm();

// Right arm: forearm + three-finger manipulator claw (open rest pose).
MeshData buildRightArm();

}  // namespace ads_gear
