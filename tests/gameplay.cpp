#include "../src/savegame.h"
#include <fstream>
#include <iterator>
#include <chrono>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
static bool blocked;
bool sceneBlocksRay(DivePoint,DivePoint,double){return blocked;}
double seabedHeight(double,double){return 0;}
void saveChecks(){
    namespace fs=std::filesystem;
    auto directory=fs::temp_directory_path()/("wrecklight-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    auto path=directory/"dive.sav";
    DiveSnapshot src,dst;src.game.begin(true);
    assert(readDive(path,dst)==ReadResult::Missing);
    assert(writeDive(path,src) && readDive(path,dst)==ReadResult::Loaded && dst.game.count()==0);
    src.camera={2.12,2.43,-5.6,123.75,-31.2};
    src.effects.lamp=false;src.game.collected[2]=true;src.game.reachedWreck=true;
    src.game.chest=ChestState::Opening;src.game.lidAngle=.82375;
    src.game.oxygen.remaining=67.125;src.game.oxygen.spare=false;
    assert(writeDive(path,src) && readDive(path,dst)==ReadResult::Loaded);
    assert(dst.camera.x==src.camera.x && dst.camera.y==src.camera.y && dst.camera.z==src.camera.z &&
           dst.camera.yaw==src.camera.yaw && dst.camera.pitch==src.camera.pitch && !dst.effects.lamp);
    assert(dst.game.paused && dst.game.chest==src.game.chest && dst.game.lidAngle==src.game.lidAngle &&
           dst.game.oxygen.remaining==67.125 && !dst.game.oxygen.spare && dst.game.count()==1);
    src.game.oxygen.remaining=0;src.game.oxygen.grace=4.125;
    src.game.chest=ChestState::Opened;src.game.lidAngle=1.82;src.game.pearlRecovered=true;
    assert(writeDive(path,src) && readDive(path,dst)==ReadResult::Loaded);
    assert(dst.game.paused && dst.game.oxygen.grace==4.125 && !dst.game.oxygen.spare && dst.game.pearlRecovered);
    src.game.collected.fill(true);
    DivePoint survey{-2.48,1.07,-1.6};
    src.game.update(survey,{0,0,-1},survey+DivePoint{2,0,0},true,false,0);
    assert(src.game.surveyNote);
    src.game.update({-1.5,2.8,10},{0,0,-1},survey,true,false,.15);
    assert(src.game.manifest && writeDive(path,src) && readDive(path,dst)==ReadResult::Loaded);
    assert(dst.game.status==DiveStatus::Completed && dst.game.manifest && dst.game.surveyNote && dst.game.count()==4);
    src.camera.y=1e8;assert(!writeDive(path,src) && readDive(path,dst)==ReadResult::Loaded);
    std::ifstream input(path);
    std::string good{std::istreambuf_iterator<char>(input),{}};input.close();
    auto invalid=[&](std::string contents,ReadResult result){
        std::ofstream(path)<<contents;
        assert(readDive(path,dst)==result && dst.game.manifest && dst.game.surveyNote);
    };
    auto bad=good;bad.replace(bad.find("compass"),7,"unknown");invalid(bad,ReadResult::Invalid);
    invalid(good.substr(0,good.size()/2),ReadResult::Invalid);
    bad=good;bad.replace(bad.find("LIGHT 1"),7,"LIGHT 9");invalid(bad,ReadResult::Unsupported);
    bad=good;bad.replace(bad.find("2.12"),4,"nan");invalid(bad,ReadResult::Invalid);
    fs::remove(path);fs::remove(directory);
}
int main(){
    saveChecks();
    for(int fps:{12,30,60,120}){
        DiveGame dive;
        auto tick=[&](double t){dive.update({}, {0,0,-1},{},false,false,t);};
        tick(0);tick(500);assert(dive.status==DiveStatus::Preparing);
        dive.begin(false);tick(501);tick(800);dive.begin(true);
        assert(!dive.oxygen.enabled && dive.oxygen.remaining==180);
        dive.restart();dive.begin(true);tick(0);
        for(int frame=1;frame<=fps*10;++frame)tick(double(frame)/fps);
        assert(std::abs(dive.oxygen.remaining-170)<1e-7);
        dive.paused=true;tick(100);dive.paused=false;tick(270);
        assert(dive.status==DiveStatus::Playing && dive.oxygen.remaining<1e-8);
        tick(275);assert(std::abs(dive.oxygen.grace-5)<1e-7);
        tick(280);assert(dive.status==DiveStatus::Failed);
        dive.restart();assert(dive.status==DiveStatus::Preparing && dive.oxygen.spare);
    }
    for(bool inTime:{true,false}){
        DiveGame dive;dive.begin(true);dive.collected[0]=true;
        DivePoint eye=supplySite()+DivePoint{0,.40,1.1};
        auto use=[&](double t,bool hold,bool aimed=true){
            dive.update(eye,{0,0,aimed?-1.:1.},eye,false,hold,t,hold);
        };
        use(0,false);use(178,true);use(179,false);assert(dive.oxygen.holdProgress==0);
        use(180,true);use(181,true,false);assert(dive.oxygen.holdStart<0);
        use(182,true);blocked=true;use(183,true);blocked=false;
        assert(dive.oxygen.holdStart<0 && dive.status==DiveStatus::Playing);
        // One frame spans both deadlines. The exchange must finish strictly before failure.
        use(inTime?187.5:188.,true);use(190.5,true);
        if(inTime){
            assert(!dive.oxygen.spare && dive.oxygen.grace==10 && dive.oxygen.remaining==179);
            use(192.5,true);assert(dive.oxygen.remaining==177 && dive.count()==1);
        }else assert(dive.status==DiveStatus::Failed && dive.oxygen.spare);
    }
    DiveGame game;
    for(int run=0;run<3;++run){
        game=DiveGame{};game.begin(false);
        assert(game.count()==0 && !game.reachedWreck);
        for(auto a:artifacts()){
            DivePoint eye=a.center+DivePoint{0,0,1};
            auto aim=[&](DivePoint dir,bool pick){game.update(eye,dir,eye,false,pick,1);};
            aim({0,0,1},true);assert(game.target==-1);
            blocked=true;aim({0,0,-1},true);assert(game.target==-1);
            blocked=false;eye.z+=2;aim({0,0,-1},true);assert(game.target==-1);
            eye.z-=2;aim({0,0,-1},false);assert(game.target==static_cast<int>(a.id));
            int before=game.count();aim({0,0,-1},true);aim({0,0,-1},true);
            assert(game.count()==before+1);
        }
        DivePoint wreck{.5,2,-5.7},start{-1.5,2.8,10};
        game.update(wreck,{0,0,-1},start,false,false,2);assert(!game.reachedWreck);
        game.update(wreck,{0,0,-1},start,true,false,3);assert(game.reachedWreck);
        game.update(start,{0,0,-1},wreck,false,false,4);assert(game.status==DiveStatus::Playing);
        game.update(start,{0,0,-1},wreck,true,false,5);assert(game.status==DiveStatus::Playing);
        assert(game.chest==ChestState::Locked && game.lidAngle==0 && !game.pearlRecovered);
        DivePoint top=pearlSite()+DivePoint{0,1,0},down{0,-1,0};
        double time=6;
        auto press=[&](DivePoint eye,bool pick=true){game.update(eye,down,eye,false,pick,time+=.05);};
        if(run%2==0){
            press(top);assert(game.inspectedLock && game.chest==ChestState::Locked && game.count()==3);
        }
        press(keySite()+DivePoint{0,1,0});assert(game.chest==ChestState::Unlockable);
        blocked=true;press(top);assert(game.chest==ChestState::Unlockable);blocked=false;
        press(top);assert(game.chest==ChestState::Opening);
        press(top);assert(game.count()==3 && game.chest==ChestState::Opening);
        auto closedLid=chestBoards(0).back();
        assert(game.chestOverlap(closedLid.center,.04)>0);
        for(int frame=0;frame<35;++frame)press(top+DivePoint{0,.55,.45},false);
        assert(game.chest==ChestState::Opened && game.chestOverlap(closedLid.center,.04)==0);
        assert(game.chestOverlap(chestBoards(game.lidAngle).back().center,.04)>0);
        DivePoint behind=chestSite()+DivePoint{0,.20,.95};
        game.update(behind,{0,0,-1},behind,false,true,time+=.05);
        assert(!game.pearlRecovered); // front wall occludes the pearl
        press(top,false);assert(game.target==Pearl);
        press(top);press(top);assert(game.count()==4 && game.pearlRecovered);
        game.update(start,{0,0,-1},wreck,true,false,time+1);assert(game.status==DiveStatus::Completed);
    }
}
