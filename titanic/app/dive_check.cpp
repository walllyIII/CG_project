#include "app/app.hpp"
#include "app/guidance.hpp"
#include "app/recorder.hpp"
#include "engine/input.hpp"
#include <initializer_list>
#include "engine/log.hpp"
#include "engine/paths.hpp"
#include "scene/silt_blow.hpp"
#include "scene/seabed_chunks.hpp"
#include <cmath>
#include <cstdlib>
#include <cstdio>

// Exercise the actual GLFW callbacks, keyboard shortcuts and modal keypad,
// including multi-digit batches arriving between two frames.
int App::verifyDemo() {
    if (!m_options.guidedDemo || m_options.view!=26 || m_freecam) return 61;
    auto& trail=m_gameplay.trail();
    auto* w=m_window->handle();
    const auto keyFn=glfwSetKeyCallback(w,nullptr);
    glfwSetKeyCallback(w,keyFn);
    const auto buttonFn=glfwSetMouseButtonCallback(w,nullptr);
    glfwSetMouseButtonCallback(w,buttonFn);
    if(!keyFn || !buttonFn)return 62;
    auto& input=Input::instance();
    input.setCursorCaptured(true);
    constexpr float dt=1.f/60.f;
    auto tick=[&](std::initializer_list<int> keys={}){
        input.newFrame();
        for(int k:keys) {
            keyFn(w,k,0,GLFW_PRESS,0);
            keyFn(w,k,0,GLFW_RELEASE,0);
        }
        const bool wasPad=trail.entering();
        handleHotkeys(true);
        auto cmd=readAds(true);
        if(!wasPad && !m_logVisible && !m_freecam && !m_panelVisible)stepDive(dt,cmd);
        updateArgus(dt,m_cameraCut);
        m_cameraCut=false;
    };
    auto wait=[&](int n){while(n-->0)tick();};
    auto f3=[&](){tick({GLFW_KEY_F3});wait(45);};
    auto jet=[&](){
        buttonFn(w,GLFW_MOUSE_BUTTON_RIGHT,GLFW_PRESS,0);
        wait(135);
        buttonFn(w,GLFW_MOUSE_BUTTON_RIGHT,GLFW_RELEASE,0);
    };
    auto dock=[&](){
        f3();
        if (!m_gameplay.awaitingPickup())return false;
        keyFn(w,GLFW_KEY_W,0,GLFW_PRESS,0);
        for(int i=0;i<450 && m_gameplay.awaitingPickup();++i)tick();
        keyFn(w,GLFW_KEY_W,0,GLFW_RELEASE,0);
        return !m_gameplay.awaitingPickup();
    };
    auto use=[&](){tick({GLFW_KEY_E});};
    wait(30);
    use();
    if(!trail.tagged())return 63;
    f3();
    if(trail.hasKey() || trail.focused()!=manifest::Target::Key)return 64;
    use();
    if(!trail.hasKey())return 65;
    f3();use();
    if(!trail.hasTape())return 66;
    for(float z:{42.9f,49.2f}) {
        // Above, inside, returning. The diver must not be sent across
        // the web between hatches while still in an entrance prism.
        for(float y:{6.9f,9.25f,13.6f}) {
            auto b=diveBearing(m_gameplay,true,{.16f,y,z},m_argusPosition);
            if(!b.label || b.position.y>=y || std::abs(b.position.z-z)>.04f)return 103;
        }
        auto b=diveBearing(m_gameplay,true,{.08f,8.1f,z},m_argusPosition,true);
        if(!b.label || b.position.y<11.35f || std::abs(b.position.z-z)>.04f)return 104;
    }
    tick({GLFW_KEY_J});
    if(!m_logVisible)return 67;
    tick({GLFW_KEY_F1,GLFW_KEY_F8,GLFW_KEY_E,GLFW_KEY_F3});
    if(!m_logVisible || m_freecam || m_panelVisible || trail.inspected())return 84;
    tick({GLFW_KEY_ESCAPE});
    if(m_logVisible || !input.cursorCaptured())return 68;
    f3();
    use();
    if(trail.outerOpen() || !trail.inspected())return 69;
    jet();use();
    if(!trail.entering())return 70;
    tick({GLFW_KEY_J});
    if(!m_showTape || m_logVisible || !trail.entering())return 88;
    const auto pos=activeCamera().position;
    tick({GLFW_KEY_F8,GLFW_KEY_9,GLFW_KEY_TAB,GLFW_KEY_F3,GLFW_KEY_BACKSPACE});
    if(!trail.digits().empty() || m_panelVisible || m_freecam || !trail.entering())return 71;
    tick({GLFW_KEY_ESCAPE});
    if(!input.cursorCaptured() || trail.entering())return 72;
    use();
    if(m_showTape)return 89;
    tick({GLFW_KEY_KP_0,GLFW_KEY_KP_0,GLFW_KEY_KP_0,GLFW_KEY_KP_ENTER});
    if(!trail.rejected() || !trail.entering())return 73;
    tick({GLFW_KEY_0+manifest::code[0]-'0',GLFW_KEY_KP_0+manifest::code[1]-'0',
          GLFW_KEY_0+manifest::code[2]-'0',GLFW_KEY_ENTER});
    if(!trail.unlocked() || trail.entering() || glm::length(activeCamera().position-pos)>.025f)return 74;
    use();
    if(trail.recovered())return 75;
    wait(124);use();
    if(!trail.returning())return 76;
    const auto station=m_argusPosition;
    tick({GLFW_KEY_F8});
    tick({GLFW_KEY_F4});
    if(!m_freecam || m_surveyShot || glm::length(m_argusPosition-station)>.001f)return 90;
    tick({GLFW_KEY_F8});
    if(!dock())return 76;
    if(!trail.delivered() || m_gameplay.collected()!=0)return 77;
    tick({GLFW_KEY_F});
    if(m_trackCase)return 78;
    wait(440);
    for(int i=0;i<4;++i){
        f3();
        if(i<3)jet();
        use();
        if(!m_gameplay.collectedAt(i))return 79+i;
    }
    if(!dock() || !m_gameplay.complete())return 83;
    tick({GLFW_KEY_F8});tick({GLFW_KEY_O});
    if(!m_freecam || !m_hideHud)return 85;
    tick({GLFW_KEY_F8});
    if(m_freecam || m_hideHud)return 86;
    tick({GLFW_KEY_F8});
    if(!m_freecam || !m_hideHud)return 87;
    tick({GLFW_KEY_F8});
    wait(440);  // let the 7 s post-delivery hold expire
    tick({GLFW_KEY_F8});
    tick({GLFW_KEY_F4});
    if(!m_freecam || m_surveyShot!=kStandOffShot || glm::length(m_argusPosition-kStandOffLamp)>.001f ||
       std::abs(activeCamera().fovY-24.f*kDegToRad)>.001f)return 91;
    tick({GLFW_KEY_F4});
    if(m_surveyShot)return 92;
    tick({GLFW_KEY_F4});
    tick({GLFW_KEY_J});
    if(m_surveyShot || m_viewIndex!=21 || std::abs(activeCamera().fovY-55.f*kDegToRad)>.001f)return 93;
    tick({GLFW_KEY_HOME});
    if(m_surveyShot!=kPromenadeShot || m_viewIndex!=kPromenadeShot)return 95;
    tick({GLFW_KEY_HOME});
    if(m_surveyShot)return 96;
    tick({GLFW_KEY_END});
    if(m_surveyShot!=kRiftShot || m_viewIndex!=kRiftShot || m_surveyElapsed!=0.f)return 97;
    tick({GLFW_KEY_END});
    if(m_surveyShot)return 98;
    tick({GLFW_KEY_PAGE_DOWN});
    if(m_surveyShot!=kRelicShot || m_viewIndex!=kRelicShot || m_surveyElapsed!=0.f)return 99;
    tick({GLFW_KEY_PAGE_DOWN});
    if(m_surveyShot)return 100;
    tick({GLFW_KEY_PAGE_UP});
    if(m_surveyShot!=kKeelShot || m_viewIndex!=kKeelShot || m_surveyElapsed!=0.f)return 101;
    tick({GLFW_KEY_PAGE_UP});
    if(m_surveyShot)return 102;
    for(float z:{42.9f,49.2f,84.f,95.f,115.3f,130.8f,42.9f}) {
        tick({GLFW_KEY_I});
        if(std::abs(activeCamera().position.z-z)>.10f)return 105;
    }
    if(!m_gameplay.complete() || !trail.delivered())return 94;
    logger::info("[route] SUCCESS demo: F3, E, J, Esc, RMB, both digit rows, retry, F, W, both deliveries, F4 survey, Home promenade, End ascent, PgDn relic and PgUp cargo, six entrances");
    return 0;
}

// Check both service paths with normal callbacks, including a deliberately
// shortened first cartridge for the reserve, timeout and restart drills.
int App::verifySupport(bool emergency,int hz) {
    if(m_freecam || m_options.guidedDemo || m_options.view!=(emergency?1:26))return 91;
    auto& in=Input::instance();
    auto* w=m_window->handle();
    const auto inputKey=glfwSetKeyCallback(w,nullptr);
    if(!inputKey)return 92;
    glfwSetKeyCallback(w,inputKey);
    in.setCursorCaptured(true);
    const float dt=1.f/float(hz);
    auto tick=[&](AdsInput a,int key=-1) {
        in.newFrame();
        if(key>0) {
            inputKey(w,key,0,GLFW_PRESS,0);
            inputKey(w,key,0,GLFW_RELEASE,0);
        }
        handleHotkeys(true);
        stepDive(dt,a);
        updateArgus(dt,m_cameraCut);
        m_cameraCut=false;
    };
    auto picture=[&](const char* name) {
        if (const char* preview=std::getenv("WL_DIVE_PREVIEW");preview && *preview=='1') {
            if(!paths::ensureDir(m_options.outputPath))return false;
            for(int i=0;i<9;++i)renderFrame(0.f,dt,i==0,false,true);
            return saveDiveFrame(name);
        }
        return true;
    };
    const auto& state=m_ads.state();
    auto& trail=m_gameplay.trail();
    if(emergency) {
        if(state.oxygenSeconds>1.f)return 93;
        for(int i=0;i<hz;++i)tick({});
        if(!state.rescueCountdown || state.missionFailed || !picture("reserve.png"))return 94;
        for(int i=0;i<hz*10;++i)tick({});
        if(!state.missionFailed || !picture("ended.png"))return 95;
        const auto old=state.position;
        AdsInput boost;boost.moveUp=1.f;boost.swim=true;boost.boost=true;
        for(int i=0;i<hz;++i)tick(boost);
        if(state.position!=old)return 96;
        tick({},GLFW_KEY_ENTER);
        if(state.missionFailed || state.rescueCountdown || state.battery<.999f ||
           state.oxygenSeconds<2879.f || m_gameplay.collected()!=0 || trail.tagged())return 97;
        if(!picture("restart.png"))return 98;
        // Repeat the short-cartridge launch in the same context to test
        // that a diver in open water can still intercept the rescue point.
        const auto pose=fixedView(1);
        m_ads.init(pose.position,pose.yawDeg*kDegToRad,pose.pitchDeg*kDegToRad);
        updateArgus(0.f,true);
        for(int i=0;i<hz && !state.rescueCountdown;++i)tick({});
        if(!state.rescueCountdown)return 99;
    } else {
        AdsInput use;use.interact=true;
        tick(use);
        if(!trail.tagged())return 100;
        for(int i=0;i<hz*3;++i)tick({});
        tick({},GLFW_KEY_I);
        if(!m_refit)return 101;
        tick({},GLFW_KEY_I);
        if(m_refit)return 102;
        tick({},GLFW_KEY_I);
        if(!m_refit || !picture("refit.png"))return 103;
    }
    const auto station=m_argusPosition;
    float yaw=state.yaw, pitch=state.pitch;
    int n=0;
    for(;n<hz*100 && !state.rescued && m_replenished<=0.f && !state.missionFailed;++n){
        if(glm::length(m_argusPosition-station)>.001f)return 104;
        const auto eye=activeCamera().position;
        const auto b=diveBearing(m_gameplay,m_trackCase,eye,station,true);
        if(!b.label)return 105;
        glm::vec3 d=b.position-eye;
        const float flat=std::hypot(d.x,d.z);
        AdsInput a;
        const float theta=flat<.14f?yaw:std::atan2(d.x,-d.z);
        a.lookYaw=clampf(std::remainder(theta-yaw,2*kPi),-3.2f*dt,3.2f*dt);
        a.lookPitch=clampf(-pitch,-2.2f*dt,2.2f*dt);
        yaw+=a.lookYaw;pitch+=a.lookPitch;
        d-=state.velocity*.22f;
        a.boost=true;
        a.moveUp=std::abs(d.y)>.13f?std::copysign(1.f,d.y):0.f;
        a.swim=a.moveUp>0;
        if(flat>.25f && std::abs(std::remainder(theta-state.yaw,2*kPi))<.15f)a.moveForward=1.f;
        tick(a);
    }
    const float gap=glm::length(activeCamera().position-station);
    if(state.missionFailed || state.rescueCountdown || m_refit || m_replenished<=0.f ||
       state.oxygenSeconds<2879.f || state.battery<.999f || gap>Ads::dockRadius+.03f ||
       (emergency?!state.rescued:!trail.tagged())) {
        logger::error("[route] service failure: gap %.3f m, battery %.3f, O2 %.2f",gap,state.battery,state.oxygenSeconds);
        return 106;
    }
    if(!picture("refilled.png"))return 107;
    for(int i=0;i<hz;++i)tick({});
    if(state.rescued || state.oxygenSeconds>=2879.5f || state.battery>=1.f)return 108;
    logger::info("[route] SUCCESS %s %dHz in %.2f s, hook %.3f m, supplies restored and draining, tag=%d",
                 emergency?"reserve, timeout, restart and rescue":"refit",hz,dt*n,gap,int(trail.tagged()));
    return 0;
}

// Reproducible input replay. The only pose is the selected launch view.
// Movement uses digital keys, mouse deltas, the normal ADS step and jet.
// No item injection, direct pose changes or bypasses of the reach checks.
int App::verifyDive(const std::string& route) {
    using V=glm::vec3;
    if(route=="streaming")return seabed_chunks::verifyStreaming()?0:101;
    if(route=="demo")return verifyDemo();
    int hz=60;
    if (const auto* v=std::getenv("WL_SIM_HZ"); v && *v) hz=std::atoi(v);
    if (hz!=30 && hz!=60 && hz!=120) return 4;
    if(route=="reserve" || route=="refit")return verifySupport(route=="reserve",hz);
    const bool guideMain=route=="guide-main" || route=="break-main";
    const bool guide=route=="guide" || guideMain || route=="bow-side";
    const bool fromBreak=route=="manifest" || route=="guide" || route=="break-main";
    const bool joint=route=="joint",salvage=route=="salvage",both=joint || route=="both",early=route=="safe";
    if ((!guide && !salvage && !both && !early && route!="manifest") || m_freecam ||
        m_options.view!=(fromBreak?26:1) || m_gameplay.total()!=4) return 3;
    const auto flag=[](const char* name){ const char* v=std::getenv(name);return v && *v=='1'; };
    const bool stills=flag("WL_DIVE_PREVIEW");
    const bool video=flag("WL_DIVE_VIDEO");
    const bool movie=flag("WL_DIVE_FILM") || video;
    if (video && (flag("WL_DIVE_FILM") || guide || salvage)) {
        logger::error("[route] video needs one of manifest, safe, joint or both, without WL_DIVE_FILM");
        return 5;
    }
    if (stills && movie) {
        logger::error("[route] choose preview frames or a movie");
        return 5;
    }
    if ((stills || movie) && !paths::ensureDir(m_options.outputPath)) return 5;
    const float dt=1.f/float(hz);
    int frame=0, output=0, dropped=0, lastFrame=-999;
    VideoRecorder recorder;
    std::vector<uint8_t> pixels;
    if(video && !recorder.open(m_options.outputPath,m_renderer.width(),m_renderer.height(),30))return 5;
    float distance=0, maxStep=0, mainGap=-1.f, pendantGap=-1.f;
    float targetYaw=m_ads.state().yaw, targetPitch=m_ads.state().pitch;
    auto& trail=m_gameplay.trail();
    const auto cam=[&]{return activeCamera().position;};
    auto image=[&](const char* file) {
        const bool cut=stills || frame-lastFrame>hz/5;
        if(cut && movie)logger::info("[route] new shot at frame %d, sim %.2f s",output-1,frame*dt);
        lastFrame=frame;
        for (int i=0;i<(cut?10:1);++i) renderFrame(frame*dt,1.f/30.f,cut && !i,false,true);
        if(video) {
            m_renderer.captureRGBA8(pixels);
            if(!recorder.append(pixels))++dropped;
        } else if (!saveDiveFrame(file)) ++dropped;
    };
    auto mark=[&](const char* name) {
        V p=cam();
        logger::info("[route] %6.2f s  %s  eye=(%.3f %.3f %.3f) focus=%d  recovered=%d",frame*dt,name,
                     p.x,p.y,p.z,int(trail.focused()),m_gameplay.collected());
        if (stills) image((std::string(name)+".png").c_str());
    };
    bool roll=false;
    auto step=[&](const AdsInput& a) {
        const V from=m_ads.state().position;
        const bool mainWas=m_gameplay.complete(), sideWas=trail.delivered();
        if(!m_logVisible)stepDive(dt,a);
        const float gap=glm::length(cam()-m_argusPosition);
        if (!mainWas && m_gameplay.complete()) mainGap=gap;
        if (!sideWas && trail.delivered()) pendantGap=gap;
        updateArgus(dt,false);
        const float delta=glm::length(m_ads.state().position-from);
        if(delta>3.15f*dt && delta>maxStep)
            logger::error("[route] step of %.4f m at %.2f %.2f %.2f to %.2f %.2f %.2f",
                          delta,from.x,from.y,from.z,m_ads.state().position.x,m_ads.state().position.y,m_ads.state().position.z);
        maxStep=std::max(maxStep,delta);
        distance+=delta;
        if (roll && movie && frame%(hz/30)==0) {
            char file[64];
            std::snprintf(file,sizeof(file),"frame_%05d.png",output++);
            image(file);
        }
        ++frame;
    };
    auto look=[&](AdsInput& a,float yaw,float pitch){
        a.lookYaw=clampf(std::remainder(yaw-targetYaw,2*kPi),-3.2f*dt,3.2f*dt);
        a.lookPitch=clampf(pitch-targetPitch,-2.2f*dt,2.2f*dt);
        targetYaw+=a.lookYaw;
        targetPitch+=a.lookPitch;
    };
    // A second pilot has no list of coordinates. Navigate using only the
    // current HUD bearing, depth and the same interaction prompts players get.
    if (guide) {
        m_trackCase=!guideMain; // the same tracking choice as F
        std::string label;
        int changedAt=0;
        bool done=false;
        int stable=0;
        for(int i=0;i<hz*1200;++i){
            if((guideMain && m_gameplay.complete()) || (!guideMain && trail.delivered())){
                done=true;
                break;
            }
            const Bearing b=diveBearing(m_gameplay,m_trackCase,cam(),m_argusPosition);
            if(!b.label)return 40;
            if (label!=b.label) {
                if(frame-changedAt>hz/2 || !frame)logger::info("[route] guide %s at %.2f s",b.label,frame*dt);
                label=b.label;changedAt=frame;stable=0;
            }
            if(frame-changedAt>hz*210)break;
            const auto& st=m_ads.state();
            const V aimAt=b.position-cam();
            const float flat=std::hypot(aimAt.x,aimAt.z);
            const bool nearby=flat<3.45f && std::abs(aimAt.y)<2.75f;
            const float yaw=flat>.2f ? std::atan2(aimAt.x,-aimAt.z) : targetYaw;
            const float pitch=nearby?clampf(std::atan2(aimAt.y,flat),-1.42f,1.42f):0.f;
            AdsInput a;
            look(a,yaw,pitch);
            a.scan=frame%(hz*7)==0;
            a.boost=true;
            const V d=aimAt-st.velocity*.22f;
            const bool clearGoal=guideMain ? m_gameplay.focusedItem()>=0 :
                trail.focused()==trail.next() && trail.focused()!=manifest::Target::None;
            if(trail.entering()){
                for(const char* c=manifest::code;*c;++c)trail.press(*c-'0');
                trail.press(manifest::Trail::Accept);
            } else if(clearGoal){
                ++stable;
                if(stable>hz/5){
                    if(guideMain && m_gameplay.focusedItem()<3)
                        a.zoom=silt_blow::clearing(m_gameplay.item(m_gameplay.focusedItem()).name)<1.f;
                    if(!guideMain && trail.focused()==manifest::Target::Safe)
                        a.zoom=silt_blow::clearing("Safe lock")<1.f;
                    a.interact=!a.zoom;
                }
            } else if (trail.unlocked() && trail.openAmount()<1.f) {
                // Wait outside the swept area.
            } else {
                stable=0;
                a.moveUp=std::abs(d.y)>.12f ? (d.y>0 ? 1.f : -1.f) : 0.f;
                a.swim=a.moveUp>0;
                a.moveForward=flat>.24f && std::abs(std::remainder(yaw-st.yaw,2*kPi))<.14f ? 1.f:0.f;
            }
            step(a);
        }
        if(!done){
            mark("guide_stalled");
            logger::error("[route] stalled towards %s after %.2f s (walk=%d, yaw=%.1f)",label.c_str(),frame*dt,
                          int(m_ads.state().mode==AdsMode::Walking),m_ads.state().yaw*kRadToDeg);
            return 41;
        }
        logger::info("[route] %s %s %dHz %.2f m in %.2f s, max step %.4f m, main=%d, side=%d",
                     maxStep>dt*3.15f?"FAIL":"SUCCESS",
                     route.c_str(),hz,distance,frame*dt,maxStep,int(m_gameplay.complete()),int(trail.delivered()));
        return maxStep>dt*3.15f?42:0;
    }
    auto aim=[&](V point,float duration,bool jet=false) {
        for(int i=0;i<int(duration*hz+.5f);++i) {
            V vec=point-cam();
            AdsInput a;
            look(a,std::atan2(vec.x,-vec.z),std::atan2(vec.y,std::hypot(vec.x,vec.z)));
            a.zoom=jet;
            step(a);
        }
    };
    // Hold heading while swimming towards the next feature, keeping
    // the camera aligned with the player instead of cutting on a turn.
    auto approach=[&](V aimAt,float stop,float time){
        for(int i=0;i<int(time*hz);++i) {
            const V d=aimAt-cam();
            const float flat=std::hypot(d.x,d.z);
            AdsInput a;
            look(a,std::atan2(d.x,-d.z),std::atan2(d.y,flat));
            if(flat<=stop)return true;
            a.moveForward=1.f;
            a.boost=true;
            step(a);
        }
        return false;
    };
    auto use=[&](V point,const char* name,float wait=1.4f) {
        aim(point,wait);
        mark(name);
        AdsInput a;
        a.interact=true;
        step(a);
        logger::info("[route] E  %.3f m  %s",glm::length(point-cam()),
                     m_gameplay.lastMessage()?m_gameplay.lastMessage():"-");
    };
    auto go=[&](V target,const char* label){
        const float start=glm::length(m_ads.state().position-target);
        int arrived=0;
        for (int i=0;i<int((15.f+3.5f*start)*hz);++i) {
            const auto& st=m_ads.state();
            V delta=target-st.position, d=delta-st.velocity*.21f;
            const float horiz=std::hypot(delta.x,delta.z);
            AdsInput a;
            look(a,kPi,0.f);
            a.boost=true;
            a.moveUp=std::fabs(d.y)>.095f?(d.y>0?1.f:-1.f):0.f;
            a.swim=a.moveUp>0;
            if (std::abs(std::remainder(targetYaw-kPi,2*kPi))<.1f){
                a.moveRight=std::fabs(d.x)>.086f?(d.x>0?-1.f:1.f):0.f;
                a.moveForward=std::fabs(d.z)>.086f?(d.z>0?1.f:-1.f):0.f;
            }
            arrived=(horiz<.20f && std::abs(delta.y)<.16f)?arrived+1:0;
            step(a);
            if (arrived>=int(.23f*hz)) {
                logger::info("[route] t=%6.2fs  %s  feet=(%.2f %.2f %.2f)",frame*dt,label,
                             st.position.x,st.position.y,st.position.z);
                return true;
            }
        }
        mark("stalled");
        logger::error("[route] could not reach %s feet=(%.2f %.2f %.2f)",label,target.x,target.y,target.z);
        return false;
    };
    auto pickup=[&](int id){
        const auto& item=m_gameplay.item(id);
        int old=m_gameplay.collected();
        aim(item.position,1.5f);
        if(id<3) {
            mark((item.id+"_buried").c_str());
            aim(item.position,1.38f,true);
            if(silt_blow::clearing(item.name)<1.f)aim(item.position,1.12f,true);
        }
        use(item.position,item.id.c_str(),1.32f);
        aim(item.position,.60f);
        mark((item.id+"_grip").c_str());
        aim(item.position,.59f);
        mark((item.id+"_carry").c_str());
        aim(item.position,1.09f);
        return m_gameplay.collectedAt(id) && m_gameplay.collected()==old+1;
    };
    auto enterHold=[&](){
        return go({0,27,42.9f},"cargo hatch") && go({0,1.2f,42.9f},"down into hold")
            && go({2.86f,.1f,45.f},"starboard aisle") && go({2.96f,.1f,50.1f},"clear car")
            && go({3.08f,-2.06f,50.80f},"safe");
    };
    auto leaveHold=[&](){
        return go({2.96f,.1f,50.1f},"clear strongbox") && go({2.86f,.1f,45.f},"pass car")
            && go({0,1.2f,42.9f},"below hatch") && go({0,19,42.9f},"clear hold");
    };
    auto unlock=[&](){
        using namespace manifest;
        aim(lock,1.15f);
        roll=true;
        use(lock,"buried");
        if(!trail.inspected() || trail.entering() || trail.outerOpen()) return false;
        aim(lock,.5f);
        aim(lock,.68f,true); mark("clearing");
        aim(lock,1.60f,true);
        logger::info("[route] lock cleared=%.3f",silt_blow::clearing("Safe lock"));
        use(lock,"lock",.6f);
        if(!trail.entering() || !trail.outerOpen()) return false;
        aim(lock,.92f);
        mark("inserted");
        roll=false;
        trail.press(1);trail.press(Trail::Erase);trail.press(Trail::Cancel);
        if(trail.entering() || trail.unlocked()) return false;
        use(lock,"retry",.2f);
        for(int i:{0,0,0})trail.press(i);
        trail.press(Trail::Accept);
        if(!trail.rejected() || trail.unlocked() || !trail.entering()) return false;
        mark("rejected");
        trail.press(Trail::Erase);
        m_showTape=true;
        roll=true;
        aim(lock,1.05f);
        for(int i=0;i<3;++i) {
            trail.press(code[i]-'0');
            aim(lock,.55f);
        }
        mark("entered");
        trail.press(Trail::Accept);
        if(!trail.unlocked() || trail.entering())return false;
        aim(pendant,.78f);
        mark("turning");
        AdsInput reach;
        reach.interact=true;
        step(reach);
        if(trail.recovered()) return false;
        aim(pendant,1.94f);
        use(pendant,"pendant",1.12f);
        aim(pendant,.61f);mark("grasp");
        aim(pendant,.57f);mark("lifted");
        aim(pendant,1.1f);
        mark("basket");
        roll=false;
        return trail.recovered() && !trail.delivered();
    };
    logger::info("[route] %s at %d Hz, launch view %d, ADS and digital input, no shortcuts",
                 route.c_str(),hz,m_options.view);
    if(salvage || both || early){
        if(!go({0,27,-12},"clear stem"))return 10;
        if(early) {
            if(!enterHold())return 11;
            use(manifest::lock,"safe_first");
            if(!trail.inspected() || trail.outerOpen() || trail.entering() || !leaveHold())return 12;
        } else if(!go({0,27,42.9f},"cargo opening") || !go({0,2.4f,42.9f},"inspect hold") ||
                  !go({0,27,42.9f},"clear hold"))return 13;
        if(!early) {
            if(!go({0,27,84},"stairwell entry") || !go({0,16.8f,84},"stairwell"))return 14;
            if(!go({.55f,16.8f,87.55f},"bell") || !pickup(0))return 15;
            if(!go({0,16.8f,84},"return to stairs") || !go({0,27,84},"clear stairs"))return 16;
            if(!go({0,27,95},"boiler hatch") || !go({0,10,95},"catwalk"))return 17;
            if(!go({.75f,8.4f,121},"nameplate") || !pickup(1))return 18;
            if(!go({0,10,95},"return to boiler hatch") || !go({0,27,95},"clear boiler"))return 19;
        }
    }
    if(!salvage && !early) {
        if (both && (!go({0,27,152},"aft of break") || !go({1.1f,5.19f,149.15f},"inspect break")))return 20;
        aim(manifest::tag,1.15f);
        roll=true;
        use(manifest::tag,"tag",1.68f);
        if(!trail.tagged())return 21;
        aim(manifest::tag,3.f);
        mark("bearing");
        roll=false;
        if(!go({1,5.3f,152},"back out") || !go({16.4f,14.54f,152},"clear break"))return 22;
    }
    auto cabin=[&]{
        if(!go({16.4f,14.54f,115.3f},"outside B-64")) return false;
        aim(manifest::breach,1.5f);
        roll=true;
        aim(manifest::breach,.64f);
        mark("breach");
        if(!approach(manifest::key,3.73f,10.f))return false;
        mark("cabin");
        if(!approach(manifest::key,1.36f,6.f))return false;
        use(manifest::key,"key");
        aim(manifest::key,.56f);mark("claw");
        aim(manifest::key,.56f);mark("carry");
        aim(manifest::key,1.11f);
        mark("tray");
        roll=false;
        return trail.hasKey() && go({11,14.55f,115.3f},"leave cabin")
            && go({16.4f,14.54f,115.3f},"out of B-64") && go({16.4f,27,115.3f},"clear starboard");
    };
    if(!early && !salvage && !cabin())return 23;
    if(!go({0,27,130.8f},"radio hatch") || !go({0,21.13f,130.8f},"radio room"))return 24;
    if(salvage || both) {
        if(!go({1.4f,21.1f,132.99f},"coil") || !pickup(2))return 25;
    }
    if(!salvage){
        if(!go({0,21.12f,132.24f},"radio aisle") || !go({-1.71f,21.13f,132.46f},"telegraph"))return 26;
        aim(manifest::tape,1.2f);
        roll=true;
        use(manifest::tape,"tape",1.65f);
        if(!trail.hasTape())return 27;
        aim(manifest::tape,.95f);
        m_logVisible=true;
        aim(manifest::tape,2.24f);
        mark("log");
        m_logVisible=false;
        roll=false;
        if(!go({0,21.12f,132.24f},"clear recorder"))return 28;
    }
    if(!go({0,21.14f,130.8f},"return to hatch") || !go({0,27,130.8f},"clear radio"))return 29;
    if(early && (!go({16.4f,27,115.3f},"high above starboard") || !cabin()))return 30;
    if(salvage || (both && !joint)){
        if(!go({-3,22.3f,136.62f},"upper deck") || !pickup(3))return 31;
        if(!go(m_argusPosition-V(0,5,0),"main handoff") || !m_gameplay.complete())return 32;
    }
    if(!salvage) {
        if(!enterHold())return 33;
        if(!unlock())return 34;
        const V beacon=m_argusPosition;
        logger::info("[route] station at %.3f %.3f %.3f",beacon.x,beacon.y,beacon.z);
        if(!leaveHold())return 35;
        if(joint) {
            if(m_gameplay.collected()!=3 || !trail.returning())return 43;
            if(!go({0,27,42.9f},"clear hatch") || !go({-3,27,136.62f},"above compass") ||
               !go({-3,22.3f,136.62f},"compass platform") || !pickup(3))return 44;
            if(m_gameplay.complete() || !trail.returning() || m_gameplay.collected()!=4)return 45;
            if(!go({-3,27,136.62f},"above deck") || !go({0,27,42.9f},"above hold"))return 46;
        }
        if (!go(beacon+V(-5.f,1.16f,-6.93f),"rendezvous"))return 36;
        aim(beacon,1.1f);
        roll=true;
        aim(beacon,.5f);
        if(trail.delivered() || !approach(beacon,4.86f,9.f))return 37;
        aim(beacon,1.55f);
        roll=false;
        mark("delivered");
        if(joint && (!m_gameplay.complete() || std::abs(mainGap-pendantGap)>1.e-4f))return 47;
    }
    const bool ok=(!salvage && !both ? m_gameplay.collected()==0 && !m_gameplay.complete() :
                   mainGap>0.f && mainGap<6.f && m_gameplay.collected()==4 && m_gameplay.complete()) &&
                  (salvage?!trail.recovered():pendantGap>0.f && pendantGap<6.f && trail.delivered()) &&
                  !m_ads.state().missionFailed && maxStep<=3.15f*dt && !dropped;
    if(ok && video && !recorder.finish())return 5;
    logger::info("[route] %s %s %dHz %.2f m in %.2f s, max step %.4f m, 4-item basket=%d/4 hook %.3f m, pendant=%d hook %.3f m, frames=%d",
                 ok?"SUCCESS":"FAIL",route.c_str(),hz,distance,frame*dt,maxStep,m_gameplay.collected(),mainGap,
                 int(trail.delivered()),pendantGap,output);
    return ok?0:37;
}
