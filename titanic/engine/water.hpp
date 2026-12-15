#pragma once
#include "engine/gl.hpp"
#include "engine/math.hpp"

// -----------------------------------------------------------------------------
// Spectral optics of deep ocean water, pre-integrated for an RGB camera.
//
// Sea water absorbs red light ~50x more strongly than blue, and the absorption
// spectrum is so steep inside the camera's red band that a single "red extinction
// coefficient" is wrong at every distance but one (the band hardens: what survives
// 5 m of water is the short-wavelength edge of the band, which then survives the
// next 5 m much better). Three RGB coefficients therefore give the classic
// "everything is cyan" CG underwater look.
//
// Instead we integrate Beer-Lambert over 31 wavelengths (400-700 nm) through
//   lamp spectrum (white LED)  x  water (Pope & Fry 1997 pure-water absorption
//   + dissolved organics + particle scattering loss)  x  camera RGB sensitivities
// and store the resulting transmittance T_rgb(path length) in a small 1D table.
// Shaders look it up with the TOTAL optical path lamp -> surface -> lens.
// The same integral gives the camera white balance (the video engineer balances
// on a white target at a working distance of a few metres).
// -----------------------------------------------------------------------------
namespace water {

constexpr int kLutSize = 256;
constexpr float kLutMaxDistance = 160.0f;   // metres of total path covered by the table

struct Optics {
    GLuint lut = 0;                    // kLutSize x 1 RGBA32F, u = sqrt(d / kLutMaxDistance)
    glm::vec3 whiteBalance{1.0f};      // camera channel gains (green = 1)
    glm::vec3 scatter{0.008f};         // band-averaged scattering coefficient (1/m)
    float laserExtinction = 0.35f;     // 650 nm beam attenuation (1/m)

    // (Re)builds the table when a parameter changed. Returns true if it was rebuilt.
    bool update(float cdom440, float turbidity, float whiteBalanceDistance);
    // Channel gains (green = 1) that make a white target at `distance` neutral (light out and back).
    glm::vec3 whiteBalanceFor(float distance) const;
    void destroy();
    glm::vec3 transmittance(float distance) const;   // CPU-side lookup of the same table

private:
    float m_cdom = -1.0f, m_turbidity = -1.0f, m_wbDistance = -1.0f;
    glm::vec3 m_table[kLutSize];
};

}  // namespace water
