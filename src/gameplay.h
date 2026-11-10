#pragma once
#include <array>
#include <string>
#include "shoal.h"

using DivePoint = wildlife::Vec;
enum class Relic { Compass, Cup, Seal };
struct Artifact { Relic id; const char* name; DivePoint center; double radius; };
enum class ChestState { Locked, Unlockable, Opening, Opened };
enum PuzzleTarget { CabinKey=3, Lockbox, Pearl };
struct ChestBoard { DivePoint center,half; double tilt; };
DivePoint chestSite();
DivePoint keySite();
DivePoint pearlSite();
std::array<ChestBoard,6> chestBoards(double lidAngle);
enum class DiveStatus { Playing, Completed, Failed };
struct OxygenTank {
    static constexpr double capacity=180.;
    static constexpr double usePerSecond=1.;
    static constexpr double lowLevel=.25*capacity;
    bool enabled=false;
    double remaining=capacity;
};
struct DiveGame {
    OxygenTank oxygen;
    bool paused=false;
    void restart();
    std::array<bool,3> collected{};
    DiveStatus status=DiveStatus::Playing;
    bool reachedWreck=false;
    int target=-1;
    ChestState chest=ChestState::Locked;
    bool pearlRecovered=false,inspectedLock=false;
    double lidAngle=0,lastUpdate=-1,feedbackUntil=0;
    const char* feedback="";
    std::string prompt() const;
    double chestOverlap(DivePoint eye,double radius) const;
    int count() const;
    void update(DivePoint eye,DivePoint forward,DivePoint previous,bool swam,bool pick,double time);
    const char* objective() const;
};
const std::array<Artifact,3>& artifacts();
bool sceneBlocksRay(DivePoint origin,DivePoint direction,double distance);
void drawArtifacts(const DiveGame& game);
void drawDiveHud(const DiveGame& game,int width,int height,double time);
