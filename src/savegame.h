#pragma once
#include "gameplay.h"
#include "effects.h"
#include <filesystem>

struct Camera {double x=-1.5,y=2.8,z=10,yaw=29,pitch=34;};
struct DiveSnapshot {DiveGame game; Camera camera; Effects effects;};
enum class ReadResult { Loaded, Missing, Invalid, Unsupported, Unavailable };
std::filesystem::path diveSavePath();
bool writeDive(const std::filesystem::path& path,const DiveSnapshot& dive);
ReadResult readDive(const std::filesystem::path& path,DiveSnapshot& dive);
