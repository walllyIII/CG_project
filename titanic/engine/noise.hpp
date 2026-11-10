#pragma once
#include "engine/math.hpp"

namespace noise {
float hash1(int x);
float hash2i(int x, int y);
float value2(float x, float y);
float value3(const glm::vec3& p);
// fBm helpers: feature scale in metres (world units).
float fbm2(float x, float y, int octaves, float lacunarity = 2.0f, float gain = 0.5f);
float fbm3(const glm::vec3& p, int octaves, float lacunarity = 2.0f, float gain = 0.5f);
float ridged2(float x, float y, int octaves);
// Fractal surface used by the seabed and for procedural textures.
float seabedHeight(float x, float z);
}
