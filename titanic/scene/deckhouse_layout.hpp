#pragma once
#include "scene/geo.hpp"
#include <array>

// Stations are measured aft of the stem, window offsets from the forward
// bulkhead. The structural shell and the surviving fittings share this layout.
namespace superstructure::house {
constexpr float kHouseS0 = 131.2f;
constexpr float kHouseS1 = 141.6f;
constexpr float kHouseHalf = 4.3f;
constexpr std::array<float,3> kWindows{2.2f,4.7f,7.2f};
constexpr float kWinHalf=.45f, kWinBottom=.85f, kWinTop=1.60f;
inline float sideHeight(float s) {
    return 2.15f + .50f*geo::vnoise2(s*1.1f+1.f,5.f);
}
} // namespace superstructure::house
