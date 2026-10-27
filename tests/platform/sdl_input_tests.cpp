#include "platform/sdl_input.hpp"
#include <SDL.h>
#include <cmath>
#include <dlfcn.h>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
namespace {
void require(bool ok, const char* message) { if (!ok) { std::fprintf(stderr,"SDL input: %s (%s)\n",message,SDL_GetError()); std::abort(); } }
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
        auto sample = [&] { time += 5000000; return input.sample(0,time); };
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
        const auto aim = sample(); require(aim.fsStickX == 0 && aim.fsStickY == 0 && aim.obj[0].x < raw.obj[0].x && aim.obj[0].y < raw.obj[0].y,"SP trigger plus D-pad pointer, no movement");
        for (unsigned i=0;i<400;++i) raw = sample();
        require(raw.obj[0].x >= 10 && raw.obj[1].x <= 1014 && raw.obj[0].y >= 34,"pointer clamped within sensor");
        set_axis(joystick,SDL_CONTROLLER_AXIS_TRIGGERRIGHT,-32768);
        set_button(joystick,SDL_CONTROLLER_BUTTON_DPAD_UP,0); set_button(joystick,SDL_CONTROLLER_BUTTON_DPAD_RIGHT,0);
        set_axis(joystick,SDL_CONTROLLER_AXIS_LEFTX,-32768);
        raw = sample(); require(raw.fsStickX == -71 && raw.fsStickY == 0,"analog stick range");
        bool backwards=false; try { input.sample(0,0); } catch(const std::invalid_argument&) { backwards=true; } require(backwards,"time validation");
        require(detach(index)==0,"disconnect virtual device");
        require(sample().err==WPAD_ERR_NO_CONTROLLER,"physical disconnect propagated");
    }
    SDL_JoystickClose(joystick); SDL_Quit();
    std::puts("SDL input: actual mapped buttons, A+B, D-pad/analog, pointer modifier, bounds and disconnect passed without video/audio");
}
