#pragma once
#include <array>
#include "shoal.h"

using DivePoint = wildlife::Vec;
enum class Relic { Compass, Cup, Seal };
struct Artifact { Relic id; const char* name; DivePoint center; double radius; };
enum class DiveStatus { Playing, Completed, Failed };
struct DiveGame {
    std::array<bool,3> collected{};
    DiveStatus status=DiveStatus::Playing;
    bool reachedWreck=false;
    int target=-1,lastFound=-1;
    double feedbackUntil=0;
    int count() const;
    void update(DivePoint eye,DivePoint forward,DivePoint previous,bool swam,bool pick,double time);
    const char* objective() const;
};
const std::array<Artifact,3>& artifacts();
bool sceneBlocksRay(DivePoint origin,DivePoint direction,double distance);
void drawArtifacts(const DiveGame& game);
void drawDiveHud(const DiveGame& game,int width,int height,double time);
