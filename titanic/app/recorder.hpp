#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// Optional capture sink for the survey camera and the scripted dive.
// The default still writes a PNG sequence. No encoder is linked to the game.
class VideoRecorder {
public:
    VideoRecorder();
    ~VideoRecorder();
    VideoRecorder(const VideoRecorder&)=delete;
    VideoRecorder& operator=(const VideoRecorder&)=delete;

    bool open(const std::string& folder,int width,int height,int fps);
    bool append(const std::vector<uint8_t>& rgba);
    bool finish();
private:
    struct State;
    std::unique_ptr<State> m;
};
