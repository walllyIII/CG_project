#pragma once
#include <string>

struct Options {
    enum class Mode { Interactive, Capture, Record, Benchmark };
    Mode mode = Mode::Interactive;
    std::string outputPath;   // capture png / record directory / benchmark csv
    int view = 1;
    int width = 2560;         // offscreen modes: render size; interactive --windowed: window size
    int height = 1440;
    int seconds = 25;
    int fps = 60;
    int frames = 600;
    int warmup = 120;
    bool benchmarkPath = false;
    bool gpuTimings = false;
    bool balanced = false;   // fewer samples only, keep the same render size and maps
    bool videoOnly = false;   // optional direct MP4 output for --record
    bool guidedDemo = false;    // enable F3 inspection stops, without completing tasks
    int vsync = 1;
    int limitFps = 0;   // interactive frame pacing only, separate from recording FPS
    bool windowed = false;    // interactive: start in a window instead of borderless fullscreen
    float scale = 1.0f;       // interactive: render resolution = window pixels * scale
    bool scaleGiven = false;  // false: pick the scale so the render is at most 1440 lines tall
    bool help = false;
};

constexpr int kViewCount = 30;

bool parseOptions(int argc, char** argv, Options& out, std::string& error);
void printUsage();
