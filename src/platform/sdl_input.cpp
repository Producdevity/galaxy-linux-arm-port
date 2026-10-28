#include "platform/sdl_input.hpp"
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace galaxy::platform {
namespace {
float axis(SDL_GameController* pad, SDL_GameControllerAxis name) {
    const int value = SDL_GameControllerGetAxis(pad, name);
    constexpr int deadzone = 8000;
    if (std::abs(value) <= deadzone) return 0;
    return float(value > 0 ? value - deadzone : value + deadzone) / float(32768 - deadzone);
}
bool button(SDL_GameController* pad, SDL_GameControllerButton name) { return SDL_GameControllerGetButton(pad, name) != 0; }
}
struct SdlInput::Impl {
    SDL_GameController* pad = nullptr;
    int requested;
    std::uint64_t previous = 0;
    bool clock_started = false;
    float pointer_x = 0, pointer_y = 0, sensor_height = 0;
    WPADFSStatus cached{};
    explicit Impl(int index) : requested(index) {
        cached.dev=WPAD_DEV_NOT_FOUND;cached.err=WPAD_ERR_NO_CONTROLLER;
        if (index < -1) throw std::invalid_argument("invalid SDL controller index");
        if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER)) throw std::runtime_error(SDL_GetError());
    }
    ~Impl() { if (pad) SDL_GameControllerClose(pad); SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER); }
    void update() {
        SDL_PumpEvents(); SDL_GameControllerUpdate();
        if (pad && !SDL_GameControllerGetAttached(pad)) { SDL_GameControllerClose(pad); pad = nullptr; }
        if (pad) return;
        for (int i = requested < 0 ? 0 : requested; i < SDL_NumJoysticks(); ++i) {
            if (SDL_IsGameController(i)) pad = SDL_GameControllerOpen(i);
            if (pad || requested >= 0) break;
        }
    }
};
SdlInput::SdlInput(int index) : impl_(std::make_unique<Impl>(index)) {}
SdlInput::~SdlInput() = default;
void SdlInput::pointer_sensor_height(unsigned channel, float height) {
    if (channel != 0) return;
    if (!std::isfinite(height) || std::abs(height) >= .75f)
        throw std::invalid_argument("invalid SDL virtual sensor-bar height");
    impl_->sensor_height = height;
}
void SdlInput::poll(std::uint64_t time) {
    auto& raw = impl_->cached;
    raw = {}; raw.dev = WPAD_DEV_NOT_FOUND; raw.err = WPAD_ERR_NO_CONTROLLER;
    auto& state = *impl_; state.update();
    if (state.clock_started && time < state.previous) throw std::invalid_argument("SDL input time moved backwards");
    const float elapsed = state.clock_started ? std::min(0.05f, float(time - state.previous) / 1.e9f) : 0;
    state.previous = time; state.clock_started = true;
    if (!state.pad) return;
    raw.dev = WPAD_DEV_FREESTYLE; raw.err = WPAD_ERR_NONE; raw.accZ = raw.fsAccZ = 100;
    const struct { SDL_GameControllerButton input; u16 output; } buttons[]{
        {SDL_CONTROLLER_BUTTON_A, WPAD_BUTTON_A}, {SDL_CONTROLLER_BUTTON_B, WPAD_BUTTON_B},
        {SDL_CONTROLLER_BUTTON_X, WPAD_BUTTON_1}, {SDL_CONTROLLER_BUTTON_Y, WPAD_BUTTON_2},
        {SDL_CONTROLLER_BUTTON_LEFTSHOULDER, WPAD_BUTTON_C}, {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, WPAD_BUTTON_Z},
        {SDL_CONTROLLER_BUTTON_START, WPAD_BUTTON_PLUS}, {SDL_CONTROLLER_BUTTON_BACK, WPAD_BUTTON_MINUS},
        {SDL_CONTROLLER_BUTTON_GUIDE, WPAD_BUTTON_HOME}};
    for (const auto& mapping : buttons) if (button(state.pad, mapping.input)) raw.button |= mapping.output;
    float x = axis(state.pad, SDL_CONTROLLER_AXIS_LEFTX), y = -axis(state.pad, SDL_CONTROLLER_AXIS_LEFTY);
    const int dx = int(button(state.pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) - int(button(state.pad, SDL_CONTROLLER_BUTTON_DPAD_LEFT));
    const int dy = int(button(state.pad, SDL_CONTROLLER_BUTTON_DPAD_UP)) - int(button(state.pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN));
    float aim_x = axis(state.pad, SDL_CONTROLLER_AXIS_RIGHTX), aim_y = -axis(state.pad, SDL_CONTROLLER_AXIS_RIGHTY);
    if (SDL_GameControllerGetAxis(state.pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000) { aim_x = float(dx); aim_y = float(dy); }
    else if (x == 0 && y == 0) { x = float(dx); y = float(dy); }
    const float length = std::hypot(x, y);
    if (length > 1) { x /= length; y /= length; }
    raw.fsStickX = static_cast<s8>(std::lround(x * 71)); raw.fsStickY = static_cast<s8>(std::lround(y * 71));
    state.pointer_x = std::clamp(state.pointer_x + aim_x * elapsed * 1.5f, -1.f, 1.f);
    state.pointer_y = std::clamp(state.pointer_y + aim_y * elapsed * 1.5f, -1.f, 1.f);
    // Invert KPAD's 1024x768 DPD normalization and calibrated screen scaling.
    const float sensor_per_screen = 512.f * (.75f - std::abs(state.sensor_height)) / 1.25f;
    const auto center_x = static_cast<s16>(std::lround(511.5f - state.pointer_x * sensor_per_screen));
    const auto center_y = static_cast<s16>(std::lround(383.5f - 512.f * state.sensor_height + state.pointer_y * sensor_per_screen));
    raw.obj[0] = {static_cast<s16>(center_x - 102), center_y, 10, 0};
    raw.obj[1] = {static_cast<s16>(center_x + 102), center_y, 10, 1};
}
WPADFSStatus SdlInput::sample(unsigned channel, std::uint64_t time) {
    if (channel != 0) { WPADFSStatus absent{};absent.dev=WPAD_DEV_NOT_FOUND;absent.err=WPAD_ERR_NO_CONTROLLER;return absent; }
    if (impl_->clock_started && time > impl_->previous)
        throw std::invalid_argument("SDL input sample requested before observation");
    return impl_->cached;
}
}
