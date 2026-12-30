// splash::Boot multi-frame steps (Hooks::stepUntil / stepProgress / overlayFades) on the headless CPU device:
// a step that needs several frames is called again until it finishes, the bar takes its real share,
// steps run in order, the game frame and the overlay run through the fade, Off runs every step in init.
// A screen of many pictures: the first one of every layer comes before the rest, and the steps wait for them, but not for ever.
#include "engine/gfx/Gfx.h"
#include "engine/splash/SplashBoot.h"
#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
using namespace aiverse;
#define CHECK(x) do{if(!(x))throw std::runtime_error(std::string(__FILE__)+":"+std::to_string(__LINE__)+": " #x);}while(false)
namespace {
std::string tga(){std::string s(18,'\0');s[2]=2;s[12]=s[14]=1;s[16]=32;s[17]=8;return s+std::string(4,'\xff');}   // one white pixel
}
int main(){
    try{
        auto dev=gfx::createCpuDevice();
        const Json block=Json::parse(R"({"base":"engine","minSeconds":0,"fadeOut":0.5})");
        auto noFiles=[](const std::string&,std::string&){return false;};   // logo images missing: background + bar only
        for(int hz : {30,60,120}) {
            splash::SplashScreen baseline, fast;
            const auto spec=Json::parse(R"({"minSeconds":3,"logos":[{"image":"first.png"},{"image":"second.png"}]})");
            // The CPU device has no splash shader. As in Boot, exercise the
            // parsed layers and the update clock without drawing.
            for(auto* bar : {&baseline,&fast})
                CHECK(bar->init(*dev,spec,noFiles) || bar->error()=="splash shader: missing native CPU shader implementation");
            const double dt=1.0/hz;
            for(auto* bar : {&baseline,&fast}) {
                bar->setProgress(0.9f);
                bar->update(dt,true);
                CHECK(!bar->imagesLoaded());
                bar->finishProgress();
                CHECK(bar->shownProgress()<1);
                for(int i=0;i<hz;++i)bar->update(dt,true);
                CHECK(bar->imagesLoaded() && bar->shownProgress()<0.91f);
                bar->setProgress(1);
                bar->update(dt,true);
            }
            int frames=0;
            while(baseline.shownProgress()<0.98f && frames<hz){baseline.update(dt,true);++frames;}
            fast.finishProgress();
            CHECK(frames>0 && frames<hz && fast.shownProgress()==1 && !fast.readyToLeave(true));
            std::printf("map progress at %d Hz: %d extra frames before, 0 after (90 to 100 percent)\n",hz,frames);
        }
        for(auto mode:{splash::Boot::Mode::Full,splash::Boot::Mode::LoadingOnly}){
            splash::Boot boot;
            std::vector<int> calls;int step1=0,frames=0,afterLoad=0,overlays=0;float lastOpacity=2,lastShown=0;bool fadeOverlay=false;
            splash::Boot::Hooks h;
            h.steps=3;
            h.stepUntil=[&](gfx::Device&,int i){calls.push_back(i);if(i==1)return ++step1>=4;return true;};
            h.stepProgress=[&](int i){return i==1?float(step1)/4.f:0.f;};
            h.weight=[](int i){return i==1?2.f:1.f;};
            h.frame=[&](gfx::Device&,double){++frames;};
            h.afterLoad=[&]{++afterLoad;};
            h.overlayFades=true;
            h.overlay=[&](gfx::Device&,double,float shown,int){
                ++overlays;CHECK(shown>=lastShown-1e-6f);lastShown=shown;
                CHECK(boot.opacity()<=lastOpacity+1e-6f);lastOpacity=boot.opacity();
                if(boot.fading())fadeOverlay=true;};
            boot.init(*dev,block,mode,noFiles,std::move(h));
            CHECK(boot.booting()&&boot.loading()&&boot.step()==-1);
            int n=0;
            for(;boot.booting()&&n<2000;++n){dev->beginFrame(64,64);boot.frame(*dev,1.0/60.0);dev->endFrame();}
            CHECK(n<2000);
            // step 0 once, step 1 four calls (three unfinished), step 2 once; in order
            CHECK((calls==std::vector<int>{0,1,1,1,1,2}));
            CHECK(afterLoad==1&&frames>0&&fadeOverlay&&overlays>6);
            CHECK(boot.opacity()==0.f&&!boot.loading());
            std::printf("mode %d: %d frames, %d game frames under the fade, %d overlays\n",int(mode),n,frames,overlays);
        }
        {   // Context restore reuses the same boot object after shutdown.
            splash::Boot boot;
            for (int generation = 0; generation < 2; ++generation) {
                int steps = 0, frames = 0, loaded = 0;
                splash::Boot::Hooks h;
                h.steps = 2;
                h.step = [&](gfx::Device&, int i) { CHECK(i == steps); ++steps; };
                h.afterLoad = [&] { CHECK(steps == 2); ++loaded; };
                h.frame = [&](gfx::Device&, double) { CHECK(loaded == 1); ++frames; };
                boot.init(*dev,block,splash::Boot::Mode::LoadingOnly,noFiles,std::move(h));
                CHECK(boot.loading() && boot.step() == -1 && boot.shownProgress() == 0);
                for(int i=0; i<300 && boot.booting(); ++i){
                    dev->beginFrame(64,64); boot.frame(*dev,1.0/60.0); dev->endFrame();
                }
                CHECK(loaded == 1 && frames > 0 && !boot.booting());
                boot.shutdown();
            }
        }
        {   // progress: the unfinished step's share counts (weights 1, 2, 1: after step 0 and half of step 1 -> 0.5)
            splash::Boot boot;int step1=0;float seen=0;
            splash::Boot::Hooks h;h.steps=3;
            h.stepUntil=[&](gfx::Device&,int i){if(i==1)return ++step1>=1000;return true;};
            h.stepProgress=[&](int){return 0.5f;};
            h.weight=[](int i){return i==1?2.f:1.f;};
            h.overlay=[&](gfx::Device&,double,float shown,int){seen=shown;};
            boot.init(*dev,block,splash::Boot::Mode::Full,noFiles,std::move(h));
            for(int k=0;k<300;++k){dev->beginFrame(64,64);boot.frame(*dev,1.0/60.0);dev->endFrame();}
            CHECK(boot.loading()&&boot.step()==1);
            CHECK(seen>0.45f&&seen<=0.5f+1e-4f);   // shown bar eases to 0.25 + 0.5 * 0.5 = 0.5, never past it
            std::printf("partial step progress shown %.3f\n",double(seen));
        }
        {   // progress.ahead: during a step that says nothing for 20 s the bar never stands and never goes back, stays below its share of
            // what is left, and the real progress takes it over again
            const Json moving=Json::parse(R"({"base":"engine","minSeconds":0,"fadeOut":0,"progress":{"ahead":0.4}})");
            splash::Boot boot;bool wait=true;float seen=0;
            splash::Boot::Hooks h;h.steps=2;
            h.stepUntil=[&](gfx::Device&,int i){return i==0||!wait;};
            h.overlay=[&](gfx::Device&,double,float shown,int){seen=shown;};
            boot.init(*dev,moving,splash::Boot::Mode::LoadingOnly,noFiles,std::move(h));
            auto run=[&](int frames){for(int k=0;k<frames&&boot.loading();++k){dev->beginFrame(64,64);boot.frame(*dev,1.0/60.0);dev->endFrame();}};
            run(120);   // step 0 is half of all: the bar has eased to it
            CHECK(boot.step()==1&&seen>0.5f&&seen<0.7f);
            for(int second=0;second<20;++second){const float before=seen;run(60);CHECK(seen>before&&seen<0.7f);}   // 0.5 + 0.4 * 0.5
            std::printf("the bar after 22 s of a silent step: %.3f\n",double(seen));
            wait=false;run(60);
            CHECK(!boot.loading());
        }
        {   // a title in pieces: the base alone in the first frame, then the first picture of every layer, then the other frames; no step before
            // the screen has opened
            const Json pieces=Json::parse(R"({"image":"base.tga","minSeconds":0,"fadeOut":0,"logos":[
                {"frames":["walk0.tga","walk1.tga","walk2.tga"],"fps":8},{"image":"letter_a.tga"},{"image":"letter_b.tga"}]})");
            for(const bool slow:{false,true}){
                std::vector<std::string> read;size_t first=0,second=0,open=0,steps=0;
                splash::Boot boot;splash::Boot::Hooks h;h.steps=1;
                h.stepUntil=[&](gfx::Device&,int){CHECK(open);++steps;return read.size()>=6;};
                boot.init(*dev,pieces,splash::Boot::Mode::LoadingOnly,[&](const std::string& path,std::string& out){
                    if(path.size()<4||path.substr(path.size()-4)!=".tga")return false;   // no atlas in this game
                    read.push_back(path);out=tga();if(slow)std::this_thread::sleep_for(std::chrono::milliseconds(40));return true;},std::move(h));
                for(int i=0;i<200&&boot.loading();++i){
                    // slow: one picture is all a frame has time for, and with 0.3 s a frame half a second is over before the letters are there
                    dev->beginFrame(64,64);boot.frame(*dev,slow?0.3:1.0/60.0);dev->endFrame();
                    if(i==0)first=read.size();
                    if(i==1)second=read.size();
                    if(!open&&boot.step()>=0)open=read.size();
                }
                CHECK((read==std::vector<std::string>{"base.tga","walk0.tga","letter_a.tga","letter_b.tga","walk1.tga","walk2.tga"}));
                CHECK(!boot.loading()&&steps>0&&first==1);
                CHECK(slow?second==2&&open==3:second>=4&&open>=4);
                std::printf("a title in pieces%s: it opens with %zu pictures of 6\n",slow?" on a slow phone":"",open);
            }
        }
        {   // Off: every step (including the multi-call one) finishes inside init
            splash::Boot boot;int step1=0;std::vector<int> calls;
            splash::Boot::Hooks h;h.steps=2;
            h.stepUntil=[&](gfx::Device&,int i){calls.push_back(i);return i!=0||++step1>=3;};
            boot.init(*dev,block,splash::Boot::Mode::Off,noFiles,std::move(h));
            CHECK(!boot.booting()&&(calls==std::vector<int>{0,0,0,1}));
        }
        std::puts("splash boot steps: ok");
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
