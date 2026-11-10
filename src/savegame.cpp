#include "savegame.h"
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace fs=std::filesystem;
fs::path diveSavePath(){
#ifdef _WIN32
    if(auto root=_wgetenv(L"LOCALAPPDATA"))return fs::path(root)/"Wrecklight"/"dive.sav";
#else
    if(auto root=std::getenv("XDG_DATA_HOME"))return fs::path(root)/"Wrecklight"/"dive.sav";
    if(auto root=std::getenv("HOME"))return fs::path(root)/".local/share/Wrecklight/dive.sav";
#endif
    return fs::path("Wrecklight-saves")/"dive.sav";
}
namespace {
bool inRange(double n,double a,double b){return std::isfinite(n) && n>=a && n<=b;}
bool valid(const DiveSnapshot& d){
    const auto& g=d.game;const auto& o=g.oxygen;const auto& c=d.camera;
    if(!inRange(c.x,-1e9,1e9) || !inRange(c.z,-1e9,1e9) || !inRange(c.y,.39,18.01) ||
       !std::isfinite(c.yaw) || !inRange(c.pitch,-85,85))return false;
    if(!inRange(o.remaining,0,o.capacity) || !inRange(o.grace,0,o.graceSeconds) ||
       o.grace<=0 || (o.remaining>0 && o.grace!=o.graceSeconds) ||
       (!o.enabled && (o.remaining!=o.capacity || !o.spare)))return false;
    if(!inRange(g.lidAngle,0,1.82) || (g.pearlRecovered && g.chest!=ChestState::Opened) ||
       (g.chest==ChestState::Opened && g.lidAngle!=1.82) ||
       (g.chest<ChestState::Opening && g.lidAngle!=0))return false;
    if(g.status==DiveStatus::Completed)return g.reachedWreck && g.count()==4 && g.manifest;
    return g.status==DiveStatus::Playing && !g.manifest;
}
constexpr const char* ids[]={"compass","cup","seal"};
}
bool writeDive(const fs::path& path,const DiveSnapshot& d){
    if(!valid(d))return false;
    std::error_code ec;
    if(!path.parent_path().empty())fs::create_directories(path.parent_path(),ec);
    if(ec)return false;
    auto tmp=path;
#ifdef _WIN32
    tmp+="."+std::to_string(GetCurrentProcessId())+".tmp";
#else
    tmp+="."+std::to_string(getpid())+".tmp";
#endif
    std::ofstream out(tmp,std::ios::trunc);
    if(!out)return false;
    out.imbue(std::locale::classic());out<<std::setprecision(std::numeric_limits<double>::max_digits10);
    const auto& g=d.game;const auto& c=d.camera;const auto& e=d.effects;
    out<<"WRECKLIGHT 1\ncamera "<<c.x<<' '<<c.y<<' '<<c.z<<' '<<c.yaw<<' '<<c.pitch
       <<"\nlights "<<e.water<<' '<<e.caustics<<' '<<e.shadows<<' '<<e.lamp;
    for(int i=0;i<3;++i)out<<"\n"<<ids[i]<<' '<<g.collected[i];
    out<<"\nlockbox "<<int(g.chest)<<' '<<g.lidAngle<<' '<<g.inspectedLock
       <<"\npearl "<<g.pearlRecovered<<"\nrecovery "<<g.reachedWreck<<' '<<g.manifest
       <<"\nseagrass_survey "<<g.surveyNote<<"\noxygen "<<g.oxygen.enabled<<' '<<g.oxygen.remaining
       <<' '<<g.oxygen.grace<<' '<<g.oxygen.spare<<"\nend\n";
    out.close();
    bool ok=false;
    if(out){
#ifdef _WIN32
        ok=MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
        fs::rename(tmp,path,ec);ok=!ec;
#endif
    }
    if(!ok)fs::remove(tmp,ec);
    return ok;
}
ReadResult readDive(const fs::path& path,DiveSnapshot& dest){
    std::error_code ec;
    auto size=fs::file_size(path,ec);
    if(ec)return ec==std::errc::no_such_file_or_directory?ReadResult::Missing:ReadResult::Unavailable;
    if(size>4096)return ReadResult::Invalid;
    std::ifstream in(path);if(!in)return ReadResult::Unavailable;
    in.imbue(std::locale::classic());
    auto tag=[&](const char* expected){std::string word;return (in>>word) && word==expected;};
    int version;
    if(!tag("WRECKLIGHT") || !(in>>version))return ReadResult::Invalid;
    if(version!=1)return ReadResult::Unsupported;
    DiveSnapshot d;auto& g=d.game;auto& c=d.camera;auto& e=d.effects;
    if(!tag("camera") || !(in>>c.x>>c.y>>c.z>>c.yaw>>c.pitch) ||
       !tag("lights") || !(in>>e.water>>e.caustics>>e.shadows>>e.lamp))return ReadResult::Invalid;
    for(int i=0;i<3;++i)if(!tag(ids[i]) || !(in>>g.collected[i]))return ReadResult::Invalid;
    int chest;
    if(!tag("lockbox") || !(in>>chest>>g.lidAngle>>g.inspectedLock) || chest<0 || chest>3 ||
       !tag("pearl") || !(in>>g.pearlRecovered) ||
       !tag("recovery") || !(in>>g.reachedWreck>>g.manifest) ||
       !tag("seagrass_survey") || !(in>>g.surveyNote) ||
       !tag("oxygen") || !(in>>g.oxygen.enabled>>g.oxygen.remaining>>g.oxygen.grace>>g.oxygen.spare) ||
       !tag("end"))return ReadResult::Invalid;
    std::string extra;if(in>>extra)return ReadResult::Invalid;
    g.chest=static_cast<ChestState>(chest);
    g.status=g.manifest?DiveStatus::Completed:DiveStatus::Playing;g.paused=!g.manifest;
    if(!valid(d))return ReadResult::Invalid;
    dest=d;return ReadResult::Loaded;
}
