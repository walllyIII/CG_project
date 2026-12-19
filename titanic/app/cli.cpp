#include "app/cli.hpp"
#include "app/views.hpp"
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>

void printUsage() {
    std::printf(
        "ABYSS SALVAGE - DSV ARGONAUT\n"
        "Usage:\n"
        "  titanic.exe                           explore in the diving suit (F2 = controls)\n"
        "  titanic.exe --windowed [--width W --height H]\n"
        "  titanic.exe --capture <out.png> --view <0-29> --width W --height H  converged still\n"
        "  titanic.exe --record <dir> --seconds 25 --fps 60 --width W --height H   PNG sequence + mp4\n"
        "  titanic.exe --benchmark <out.csv> --frames 600 --warmup 120          wall-clock benchmark\n"
        "Options:\n"
        "  --guided-demo   enable F3 inspection stops in the suit, no inventory changes\n"
        "  --video-only     pipe --record frames to FFmpeg without PNGs (even dimensions)\n"
        "  --gpu-timings     append GPU pass times (ms) to --benchmark CSV, for profiling only\n"
        "  --balanced        lower PCSS, fog and AO sample counts at the requested resolution\n"
        "  --benchmark-path  use the recording path during --benchmark (views 27 to 29 select ROV tours)\n"
        "  --view N     camera preset: 0 near survey, 1 bow approach, 2 stem + anchor,\n"
        "               3 anchor / backscatter, 4 forecastle deck, 5 hull plating,\n"
        "               6 well deck / foremast, 7 boat deck / davits, 8 torn break, 9 DSV ARGONAUT,\n"
        "               10 superstructure, 11 boat deck top, 12 ADS walk, 13 ADS swim, 14 ADS dig,\n"
        "               15-20 bow survey (0), 21-25 rooms (J), 26 B-64 investigation at the break\n"
        "               27 remote ROV survey at 45 m, 24 degree vertical field of view\n"
        "               28 close gallery to B-64 key, 36 s ROV survey (Page Down)\n"
        "               29 steam winch to cargo via No. 3, 44 s ROV survey (Page Up)\n"
        "  F4           start or stop the 20 s stand-off survey in ROV mode\n"
        "  --width W / --height H   render size (offscreen modes) or window size (--windowed)\n"
        "  --scale S    interactive render scale, 0.25 .. 1.0 (default: 1.0, or less on displays\n"
        "               taller than 1440 lines so the render stays at 1440p)\n"
        "  --limit-fps N  interactive cap, 20..240 or 0 to disable (default 0)\n"
        "  --vsync 0|1  vertical sync (interactive default 1)\n"
        "  Home / End   enter B-64 / rise from the fallen gallery to the deck (ROV)\n"
        "  Y            loop the 24 s bow survey in free flight (F8), WASD or Y to exit\n"
        "  --help       show this message\n");
}

namespace {
bool parseInt(const std::string& text, int& value) {
    if (text.empty()) return false;
    char* end = nullptr;
    long v = std::strtol(text.c_str(), &end, 10);
    if (!end || *end != '\0') return false;
    value = (int)v;
    return true;
}
bool parseFloat(const std::string& text, float& value) {
    if (text.empty()) return false;
    char* end = nullptr;
    float v = std::strtof(text.c_str(), &end);
    if (!end || *end != '\0') return false;
    value = v;
    return true;
}
}  // namespace

bool parseOptions(int argc, char** argv, Options& out, std::string& error) {
    int modeCount = 0;
    bool sizeGiven = false;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        auto requireValue = [&](std::string& value) -> bool {
            if (i + 1 >= argc) {
                error = "missing value after " + arg;
                return false;
            }
            value = argv[++i];
            return true;
        };
        auto intOption = [&](int& target) -> bool {
            std::string value;
            if (!requireValue(value)) return false;
            if (!parseInt(value, target)) {
                error = "invalid " + arg + " value: " + value;
                return false;
            }
            return true;
        };
        std::string value;
        if (arg == "--help" || arg == "-h") {
            out.help = true;
            return true;
        } else if (arg == "--capture") {
            if (!requireValue(value)) return false;
            out.mode = Options::Mode::Capture;
            out.outputPath = value;
            ++modeCount;
        } else if (arg == "--record") {
            if (!requireValue(value)) return false;
            out.mode = Options::Mode::Record;
            out.outputPath = value;
            if (!sizeGiven) { out.width = 1920; out.height = 1080; }
            ++modeCount;
        } else if (arg == "--benchmark") {
            if (!requireValue(value)) return false;
            out.mode = Options::Mode::Benchmark;
            out.outputPath = value;
            out.vsync = 0;
            ++modeCount;
        } else if (arg == "--guided-demo") {
            out.guidedDemo = true;
        } else if (arg == "--video-only") {
            out.videoOnly = true;
        } else if (arg == "--balanced") {
            out.balanced = true;
        } else if (arg == "--gpu-timings") {
            out.gpuTimings = true;
        } else if (arg == "--benchmark-path") {
            out.benchmarkPath = true;
        } else if (arg == "--windowed") {
            out.windowed = true;
        } else if (arg == "--scale") {
            if (!requireValue(value)) return false;
            if (!parseFloat(value, out.scale)) { error = "invalid --scale value: " + value; return false; }
            out.scaleGiven = true;
        } else if (arg == "--view") {
            if (!intOption(out.view)) return false;
        } else if (arg == "--width") {
            if (!intOption(out.width)) return false;
            sizeGiven = true;
        } else if (arg == "--height") {
            if (!intOption(out.height)) return false;
            sizeGiven = true;
        } else if (arg == "--seconds") {
            if (!intOption(out.seconds)) return false;
        } else if (arg == "--fps") {
            if (!intOption(out.fps)) return false;
        } else if (arg == "--frames") {
            if (!intOption(out.frames)) return false;
        } else if (arg == "--warmup") {
            if (!intOption(out.warmup)) return false;
        } else if (arg == "--limit-fps") {
            if (!intOption(out.limitFps)) return false;
        } else if (arg == "--vsync") {
            if (!intOption(out.vsync)) return false;
        } else {
            error = "unknown argument: " + arg;
            return false;
        }
    }
    if (modeCount > 1) {
        error = "--capture / --record / --benchmark are mutually exclusive";
        return false;
    }
    if (out.videoOnly && (out.mode != Options::Mode::Record || (out.width&1) || (out.height&1))) {
        error = "--video-only requires --record and even dimensions";
        return false;
    }
    if (out.gpuTimings && out.mode != Options::Mode::Benchmark) {
        error = "--gpu-timings requires --benchmark";
        return false;
    }
    if (out.benchmarkPath && out.mode != Options::Mode::Benchmark) {
        error = "--benchmark-path requires --benchmark";
        return false;
    }
    if (out.mode == Options::Mode::Interactive && out.windowed && !sizeGiven) {
        out.width = 1920;
        out.height = 1080;
    }
    if (out.mode != Options::Mode::Interactive && out.outputPath.empty()) {
        error = "output path must not be empty";
        return false;
    }
    if (out.width < 64 || out.height < 64 || out.width > 8192 || out.height > 8192) {
        error = "width/height out of range (64..8192)";
        return false;
    }
    if (out.view < 0 || out.view >= kViewCount) {
        error = "--view must be 0.." + std::to_string(kViewCount - 1);
        return false;
    }
    if (out.guidedDemo && rovOnly(out.view)) {
        error = "--guided-demo uses the suit and cannot be combined with a dedicated ROV tour";
        return false;
    }
    if (!std::isfinite(out.scale) || out.scale < 0.25f || out.scale > 1.0f) {
        error = "--scale must be 0.25..1.0";
        return false;
    }
    if (out.fps <= 0 || out.fps > 240) {
        error = "--fps must be 1..240";
        return false;
    }
    if (out.seconds <= 0 || out.seconds > 120) {
        error = "--seconds must be 1..120";
        return false;
    }
    if (out.frames <= 0) {
        error = "--frames must be positive";
        return false;
    }
    if (out.warmup < 0) {
        error = "--warmup must be >= 0";
        return false;
    }
    if (out.limitFps != 0 && (out.limitFps < 20 || out.limitFps > 240)) {
        error = "--limit-fps must be 0 or 20..240";
        return false;
    }
    if (out.limitFps && out.mode != Options::Mode::Interactive) {
        error = "--limit-fps only applies to interactive windows";
        return false;
    }
    if (out.vsync != 0 && out.vsync != 1) {
        error = "--vsync must be 0 or 1";
        return false;
    }
    return true;
}
