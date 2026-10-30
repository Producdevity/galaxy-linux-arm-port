#include "platform/sdl_input.hpp"
#include "compat/native_heap.hpp"
#include <JSystem/JKernel/JKRExpHeap.hpp>
#include <revolution/kpad.h>
#include <array>
#include <SDL.h>
#include <cmath>
#include <dlfcn.h>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <vector>
namespace {
void require(bool ok, const char* message) { if (!ok) { std::fprintf(stderr,"SDL input: %s (%s)\n",message,SDL_GetError()); std::abort(); } }
using SetButton=int (*)(SDL_Joystick*,int,Uint8);
using SetAxis=int (*)(SDL_Joystick*,int,Sint16);
JKRExpHeap* work_heap=nullptr;
void* input_allocate(u32 bytes){return work_heap->alloc(bytes,32);}
u8 input_release(void* p){work_heap->free(p);return 1;}
struct TimedInput:galaxy::platform::InputBackend {
    galaxy::platform::SdlInput sdl;
    std::uint64_t now=0;unsigned polls=0;
    explicit TimedInput(int index):sdl(index){}
    std::uint64_t monotonic_ns()override{return now;}
    void poll(std::uint64_t time)override{++polls;sdl.poll(time);}
    void pointer_sensor_height(unsigned channel,float height)override{sdl.pointer_sensor_height(channel,height);}
    WPADFSStatus sample(unsigned channel,std::uint64_t time)override{return sdl.sample(channel,time);}
};
void verify_kpad_pointer(int index,SDL_Joystick* joystick,SetButton set_button,SetAxis set_axis){
    for(int i=0;i<SDL_CONTROLLER_BUTTON_MAX;++i)set_button(joystick,i,0);
    for(int i=0;i<SDL_CONTROLLER_AXIS_MAX;++i)set_axis(joystick,i,0);
    set_axis(joystick,SDL_CONTROLLER_AXIS_TRIGGERLEFT,-32768);set_axis(joystick,SDL_CONTROLLER_AXIS_TRIGGERRIGHT,-32768);
    alignas(64)std::array<unsigned char,1024*1024> arena{};
    require(galaxy::compat::configure_heap_arena(arena.data(),arena.size()),"pointer fixture arena");
    auto* root=JKRExpHeap::createRoot(1,false);require(root,"pointer fixture root");
    work_heap=JKRExpHeap::create(WPADGetWorkMemorySize()+0xd0,root,false);require(work_heap,"pointer fixture work heap");
    {
        TimedInput input(index);galaxy::platform::NativeInputBinding binding(input);
        WPADRegisterAllocator(input_allocate,input_release);KPADInit();
        KPADSetPosParam(0,0,1);KPADSetHoriParam(0,0,1);KPADSetDistParam(0,0,1);
        std::array<KPADStatus,120> output{};KPADRead(0,output.data(),120);
        auto read=[&](std::uint64_t elapsed){input.now+=elapsed;return KPADRead(0,output.data(),120);};
        for(unsigned i=0;i<60;++i)read(5000000);
        require(output[0].dpd_valid_fg==2&&std::abs(output[0].pos.x)<.01f&&std::abs(output[0].pos.y)<.01f,
                "SDL neutral pointer is centered through original KPAD aiming calibration");
        set_axis(joystick,SDL_CONTROLLER_AXIS_TRIGGERRIGHT,32767);set_button(joystick,SDL_CONTROLLER_BUTTON_DPAD_RIGHT,1);
        const auto polls=input.polls;const auto count=read(500000000);
        require(count==100&&input.polls-polls==1,"one current physical observation supplies bounded KPAD history");
        require(output[0].pos.x>.04f&&output[0].pos.x<.10f&&std::abs(output[0].pos.y)<.01f,
                "newly observed aim is not retroactively integrated across stalled history");
        require(std::abs(output[0].ex_status.fs.stick.x)<.001f,"pointer modifier suppresses movement");
        set_button(joystick,SDL_CONTROLLER_BUTTON_DPAD_RIGHT,0);set_button(joystick,SDL_CONTROLLER_BUTTON_DPAD_UP,1);read(200000000);
        require(output[0].pos.y<-.04f&&output[0].pos.y>-.10f,"physical Up moves toward the top of the game screen");
        set_button(joystick,SDL_CONTROLLER_BUTTON_DPAD_RIGHT,1);
        for(unsigned i=0;i<20;++i)read(50000000);
        auto at_corner=[&]{require(output[0].dpd_valid_fg==2&&output[0].pos.x>.98f&&output[0].pos.x<1.01f&&
            output[0].pos.y<-.98f&&output[0].pos.y>-1.01f,"normalized aim reaches a valid screen corner without overshoot");};
        at_corner();
        for(float height:{.35f,0.f,-.35f}){KPADSetSensorHeight(0,height);read(50000000);at_corner();}
    }
    root->destroy();require(galaxy::compat::reset_heap_arena_configuration(),"pointer fixture teardown");work_heap=nullptr;
}

}
// Mirrors WPadHVSwing: a swing while the latest acceleration is at least 1 g away
// from the sample 20 before it, checked once per frame; Mario spins on its rising edge.
void verify_kpad_spin(int index,SDL_Joystick* joystick,SetButton set_button,SetAxis set_axis){
    for(int i=0;i<SDL_CONTROLLER_BUTTON_MAX;++i)set_button(joystick,i,0);
    for(int i=0;i<SDL_CONTROLLER_AXIS_MAX;++i)set_axis(joystick,i,0);
    set_axis(joystick,SDL_CONTROLLER_AXIS_TRIGGERLEFT,-32768);set_axis(joystick,SDL_CONTROLLER_AXIS_TRIGGERRIGHT,-32768);
    alignas(64)std::array<unsigned char,1024*1024> arena{};
    require(galaxy::compat::configure_heap_arena(arena.data(),arena.size()),"spin fixture arena");
    auto* root=JKRExpHeap::createRoot(1,false);require(root,"spin fixture root");
    work_heap=JKRExpHeap::create(WPADGetWorkMemorySize()+0xd0,root,false);require(work_heap,"spin fixture work heap");
    {
        TimedInput input(index);galaxy::platform::NativeInputBinding binding(input);
        WPADRegisterAllocator(input_allocate,input_release);KPADInit();
        KPADSetAccParam(0,0,.15f);  // WPadAcceleration's smoothing
        std::array<KPADStatus,120> output{};KPADRead(0,output.data(),120);
        std::vector<Vec> history;unsigned swings=0;bool swinging=false;
        auto frame=[&]{
            input.now+=16666667;
            for(int i=KPADRead(0,output.data(),120)-1;i>=0;--i)history.push_back(output[i].acc);
            if(history.size()<=20)return;
            const auto& now=history.back();const auto& past=history[history.size()-21];
            const bool swing=std::hypot(now.x-past.x,now.y-past.y,now.z-past.z)>=1;
            swings+=swing&&!swinging;swinging=swing;
        };
        auto tap=[&](SDL_GameControllerButton button){set_button(joystick,button,1);frame();set_button(joystick,button,0);};
        for(unsigned i=0;i<60;++i)frame();
        require(swings==0,"no swing at rest");
        tap(SDL_CONTROLLER_BUTTON_X);for(unsigned i=0;i<60;++i)frame();
        require(swings==1&&!swinging,"one press reads as exactly one swing");
        tap(SDL_CONTROLLER_BUTTON_Y);for(unsigned i=0;i<6;++i)frame();
        tap(SDL_CONTROLLER_BUTTON_X);for(unsigned i=0;i<60;++i)frame();
        require(swings==3,"a press during the ease-back is another single swing");
        set_button(joystick,SDL_CONTROLLER_BUTTON_X,1);for(unsigned i=0;i<60;++i)frame();
        require(swings==4,"holding the button spins once");
        set_button(joystick,SDL_CONTROLLER_BUTTON_X,0);
    }
    root->destroy();require(galaxy::compat::reset_heap_arena_configuration(),"spin fixture teardown");work_heap=nullptr;
}
int main() {
    // The production backend supports SDL 2.0.9; this fixture needs the runtime's newer virtual-device API.
    const auto attach = reinterpret_cast<int (*)(SDL_JoystickType,int,int,int)>(dlsym(RTLD_DEFAULT,"SDL_JoystickAttachVirtual"));
    const auto detach = reinterpret_cast<int (*)(int)>(dlsym(RTLD_DEFAULT,"SDL_JoystickDetachVirtual"));
    const auto set_button = reinterpret_cast<int (*)(SDL_Joystick*,int,Uint8)>(dlsym(RTLD_DEFAULT,"SDL_JoystickSetVirtualButton"));
    const auto set_axis = reinterpret_cast<int (*)(SDL_Joystick*,int,Sint16)>(dlsym(RTLD_DEFAULT,"SDL_JoystickSetVirtualAxis"));
    if (!(attach && detach && set_button && set_axis)) { std::puts("SKIP: SDL runtime lacks virtual-device API"); return 77; }
    require(SDL_Init(SDL_INIT_GAMECONTROLLER) == 0,"headless controller subsystem");
    const int index = attach(SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_CONTROLLER_AXIS_MAX, SDL_CONTROLLER_BUTTON_MAX, 0);
    if (index < 0) { std::printf("SKIP: SDL virtual controllers unavailable: %s\n", SDL_GetError()); SDL_Quit(); return 77; }
    auto* joystick = SDL_JoystickOpen(index); require(joystick,"virtual joystick handle");
    {
        galaxy::platform::SdlInput input(index);
        std::uint64_t time = 0;
        auto sample = [&] { time += 5000000; input.poll(time); return input.sample(0,time); };
        const auto neutral = sample();
        require(neutral.err == WPAD_ERR_NONE && neutral.dev == WPAD_DEV_FREESTYLE && neutral.accZ == 100 && neutral.fsAccZ == 100,"neutral connected Nunchuk");
        require(neutral.button == 0 && neutral.fsStickX == 0 && neutral.fsStickY == 0 && neutral.obj[0].x == 410 && neutral.obj[1].x == 614,"neutral buttons/stick/IR");
        require(input.sample(1,time).err == WPAD_ERR_NO_CONTROLLER,"unused ports disconnected");
        require(!set_button(joystick,SDL_CONTROLLER_BUTTON_A,1) && !set_button(joystick,SDL_CONTROLLER_BUTTON_B,1),"set A+B");
        auto raw = sample(); require((raw.button & (WPAD_BUTTON_A|WPAD_BUTTON_B)) == (WPAD_BUTTON_A|WPAD_BUTTON_B),"actual SDL simultaneous A+B");
        set_button(joystick,SDL_CONTROLLER_BUTTON_A,0); set_button(joystick,SDL_CONTROLLER_BUTTON_B,0);
        set_button(joystick,SDL_CONTROLLER_BUTTON_DPAD_RIGHT,1);
        raw = sample(); require(raw.button == 0 && raw.fsStickX == 71 && raw.fsStickY == 0,"SP D-pad movement");
        set_button(joystick,SDL_CONTROLLER_BUTTON_DPAD_UP,1);
        raw = sample(); require(raw.fsStickX == 50 && raw.fsStickY == 50,"circular diagonal bound");
        set_axis(joystick,SDL_CONTROLLER_AXIS_TRIGGERRIGHT,32767);
        const auto aim = sample(); require(aim.fsStickX == 0 && aim.fsStickY == 0 && aim.obj[0].x < raw.obj[0].x && aim.obj[0].y > raw.obj[0].y,"SP trigger plus D-pad pointer, no movement");
        for (unsigned i=0;i<400;++i) raw = sample();
        require(raw.obj[0].x >= 10 && raw.obj[1].x <= 1014 && raw.obj[0].y >= 34,"pointer clamped within sensor");
        set_axis(joystick,SDL_CONTROLLER_AXIS_TRIGGERRIGHT,-32768);
        set_button(joystick,SDL_CONTROLLER_BUTTON_DPAD_UP,0); set_button(joystick,SDL_CONTROLLER_BUTTON_DPAD_RIGHT,0);
        set_axis(joystick,SDL_CONTROLLER_AXIS_LEFTX,-32768);
        raw = sample(); require(raw.fsStickX == -71 && raw.fsStickY == 0,"analog stick range");
        bool backwards=false; try { input.poll(0); } catch(const std::invalid_argument&) { backwards=true; } require(backwards,"time validation");
        verify_kpad_pointer(index,joystick,set_button,set_axis);
        verify_kpad_spin(index,joystick,set_button,set_axis);
        require(detach(index)==0,"disconnect virtual device");
        require(sample().err==WPAD_ERR_NO_CONTROLLER,"physical disconnect propagated");
    }
    SDL_JoystickClose(joystick); SDL_Quit();
    std::puts("SDL input: actual mapped buttons, A+B, D-pad/analog, pointer modifier, spin, bounds and disconnect passed without video/audio");
}
