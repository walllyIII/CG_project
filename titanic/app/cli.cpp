#include "app/cli.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

void printUsage() {
    std::printf(
        "TITANIC SURVEY - ROV HERCULES (teaser build)\n"
        "Usage:\n"
        "  titanic.exe                                                        interactive, 2560x1440\n"
        "  titanic.exe --capture <out.png> --view <0-3> --width W --height H  fixed-view screenshot\n"
        "  titanic.exe --record <dir> --seconds 25 --fps 60 --width W --height H  PNG sequence + mp4\n"
        "  titanic.exe --benchmark <out.csv> --frames 600 --warmup 120 --vsync 0  wall-clock benchmark\n"
        "Common options:\n"
        "  --view N     fixed camera view 0..3 (0=far, 1=approach, 2=stem, 3=backscatter)\n"
        "  --width W    render width in pixels\n"
        "  --height H   render height in pixels\n"
        "  --vsync 0|1  vertical sync (interactive default 1)\n"
        "  --help       show this message\n");
}

namespace {
bool parsePositiveInt(const std::string& text, int& value) {
    if (text.empty()) return false;
    char* end = nullptr;
    long v = std::strtol(text.c_str(), &end, 10);
    if (!end || *end != '\0') return false;
    value = (int)v;
    return true;
}
}

bool parseOptions(int argc, char** argv, Options& out, std::string& error) {
    int modeCount = 0;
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
        std::string value;
        if (arg == "--help" || arg == "-h") {
            out.help = true;
            return true;
        } else if (arg == "--capture") {
            if (!requireValue(value)) return false;
            out.mode = Options::Mode::Capture;
            out.outputPath = value;
            out.width = 2560;
            out.height = 1440;
            ++modeCount;
        } else if (arg == "--record") {
            if (!requireValue(value)) return false;
            out.mode = Options::Mode::Record;
            out.outputPath = value;
            out.width = 1920;
            out.height = 1080;
            ++modeCount;
        } else if (arg == "--benchmark") {
            if (!requireValue(value)) return false;
            out.mode = Options::Mode::Benchmark;
            out.outputPath = value;
            out.width = 2560;
            out.height = 1440;
            out.vsync = 0;
            ++modeCount;
        } else if (arg == "--view") {
            if (!requireValue(value)) return false;
            if (!parsePositiveInt(value, out.view)) { error = "invalid --view value: " + value; return false; }
        } else if (arg == "--width") {
            if (!requireValue(value)) return false;
            if (!parsePositiveInt(value, out.width)) { error = "invalid --width value: " + value; return false; }
        } else if (arg == "--height") {
            if (!requireValue(value)) return false;
            if (!parsePositiveInt(value, out.height)) { error = "invalid --height value: " + value; return false; }
        } else if (arg == "--seconds") {
            if (!requireValue(value)) return false;
            if (!parsePositiveInt(value, out.seconds)) { error = "invalid --seconds value: " + value; return false; }
        } else if (arg == "--fps") {
            if (!requireValue(value)) return false;
            if (!parsePositiveInt(value, out.fps)) { error = "invalid --fps value: " + value; return false; }
        } else if (arg == "--frames") {
            if (!requireValue(value)) return false;
            if (!parsePositiveInt(value, out.frames)) { error = "invalid --frames value: " + value; return false; }
        } else if (arg == "--warmup") {
            if (!requireValue(value)) return false;
            if (!parsePositiveInt(value, out.warmup)) { error = "invalid --warmup value: " + value; return false; }
        } else if (arg == "--vsync") {
            if (!requireValue(value)) return false;
            if (!parsePositiveInt(value, out.vsync)) { error = "invalid --vsync value: " + value; return false; }
        } else {
            error = "unknown argument: " + arg;
            return false;
        }
    }
    if (modeCount > 1) {
        error = "--capture / --record / --benchmark are mutually exclusive";
        return false;
    }
    if (out.help) return true;
    if (out.mode != Options::Mode::Interactive && out.outputPath.empty()) {
        error = "output path must not be empty";
        return false;
    }
    if (out.width < 64 || out.height < 64 || out.width > 8192 || out.height > 8192) {
        error = "width/height out of range (64..8192)";
        return false;
    }
    if (out.view < 0 || out.view > 3) {
        error = "--view must be 0..3";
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
    if (out.vsync != 0 && out.vsync != 1) {
        error = "--vsync must be 0 or 1";
        return false;
    }
    return true;
}
