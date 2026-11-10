#pragma once
#include <string>

struct Options {
    enum class Mode { Interactive, Capture, Record, Benchmark };
    Mode mode = Mode::Interactive;
    std::string outputPath;   // capture png / record directory / benchmark csv
    int view = 1;
    int width = 2560;
    int height = 1440;
    int seconds = 25;
    int fps = 60;
    int frames = 600;
    int warmup = 120;
    int vsync = 1;
    bool help = false;
};

bool parseOptions(int argc, char** argv, Options& out, std::string& error);
void printUsage();
