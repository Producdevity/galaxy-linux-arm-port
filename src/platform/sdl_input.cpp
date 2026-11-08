#include "platform/sdl_input.hpp"
#include "platform/cutscene_skip.hpp"
#include "platform/native_system.hpp"
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace galaxy::platform {
namespace {
float axis(SDL_GameController* pad, SDL_GameControllerAxis name) {
    const int value = SDL_GameControllerGetAxis(pad, name);
    constexpr int deadzone = 8000;
    if (std::abs(value) <= deadzone) return 0;
    return float(value > 0 ? value - deadzone : value + deadzone) / float(32768 - deadzone);
}
bool button(SDL_GameController* pad, SDL_GameControllerButton name) { return SDL_GameControllerGetButton(pad, name) != 0; }
// The pause menu's Pointer Speed, 1 to 5, scales the pointer; 3 keeps the port's own speed.
constexpr float pointer_speed_scales[pointer_speed_levels]{.5f, .7f, 1.f, 1.4f, 2.f};
// Handhelds print the Nintendo layout: A on the right, B below, X above and Y on the left. SDL
// names buttons by their place in the Xbox layout (A below, B on the right), so each printed
// label reads the SDL button in its place.
constexpr SDL_GameControllerButton labelled_a = SDL_CONTROLLER_BUTTON_B, labelled_b = SDL_CONTROLLER_BUTTON_A,
                                   labelled_x = SDL_CONTROLLER_BUTTON_Y, labelled_y = SDL_CONTROLLER_BUTTON_X;
// A face-button press stands in for shaking the Remote. The game reads a swing
// when the acceleration moves at least 1 g from its value 100 ms earlier, so a
// press steps 1.5 g sideways, holds past that window, then eases back too slowly
// to read as a second swing. Presses alternate direction, so one made during the
// ease-back still steps by more than 1 g.
class Shake {
public:
    void press(std::uint64_t time) { previous_ = current_; current_ = {time, -current_.sign, true}; }
    // In g, at any sample time up to the latest observation.
    float acceleration(std::uint64_t time) const { return (time >= current_.start ? current_ : previous_).at(time); }
private:
    struct Gesture {
        std::uint64_t start = 0;
        float sign = -1;
        bool active = false;
        float at(std::uint64_t time) const {
            constexpr std::uint64_t hold = 100000000, ease = 190000000;
            if (!active || time < start) return 0;
            const auto elapsed = time - start;
            if (elapsed < hold) return sign * 1.5f;
            if (elapsed >= hold + ease) return 0;
            return sign * 1.5f * (1 - float(elapsed - hold) / float(ease));
        }
    };
    Gesture current_, previous_;
};
}
struct SdlInput::Impl {
    SDL_GameController* pad = nullptr;
    int requested;
    unsigned sticks;
    std::uint64_t previous = 0;
    bool clock_started = false;
    float pointer_x = 0, pointer_y = 0, sensor_height = 0;
    Shake shake;
    ControlMap controls;
    bool spin_held = false, right_stick_seen = false, swap_left;
    WPADFSStatus cached{};
    Impl(int index, unsigned analog_sticks, const ControlMap& map, bool swap_l)
        : requested(index), sticks(analog_sticks), controls(map), swap_left(swap_l) {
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
SdlInput::SdlInput(int index, unsigned analog_sticks, const ControlMap& controls, bool swap_left)
    : impl_(std::make_unique<Impl>(index, analog_sticks, controls, swap_left)) {}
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
    if (!state.pad) { state.spin_held = false; set_cutscene_skip_held(false); return; }
    raw.dev = WPAD_DEV_FREESTYLE; raw.err = WPAD_ERR_NONE; raw.accZ = raw.fsAccZ = 100;
    bool left_trigger = SDL_GameControllerGetAxis(state.pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000;
    bool left_shoulder = button(state.pad, SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
    if (state.swap_left) std::swap(left_trigger, left_shoulder);
    const bool right_trigger = SDL_GameControllerGetAxis(state.pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000;
    float x = axis(state.pad, SDL_CONTROLLER_AXIS_LEFTX), y = -axis(state.pad, SDL_CONTROLLER_AXIS_LEFTY);
    const int dx = int(button(state.pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) - int(button(state.pad, SDL_CONTROLLER_BUTTON_DPAD_LEFT));
    const int dy = int(button(state.pad, SDL_CONTROLLER_BUTTON_DPAD_UP)) - int(button(state.pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN));
    float aim_x = axis(state.pad, SDL_CONTROLLER_AXIS_RIGHTX), aim_y = -axis(state.pad, SDL_CONTROLLER_AXIS_RIGHTY);
    // ANALOG_STICKS can be wrong, so a right stick only counts once it has moved.
    if (std::hypot(aim_x, aim_y) > .5f) state.right_stick_seen = true;
    // Screens that stop Mario (patch 0200) aim with the left stick too, which then moves only the
    // pointer; without a right stick their D-pad aims as well.
    const bool menu = menu_pointer();
    const bool menu_dpad_aims = menu && !state.right_stick_seen;
    // Without any stick the D-pad moves Mario, and the left trigger turns it into the camera.
    const bool dpad_moves = state.sticks == 0 && !right_trigger && !left_trigger && !menu_dpad_aims;
    // The triggers also modify the D-pad, so their controls act only without it, and the right
    // trigger's only once a right stick has moved.
    const bool dpad_held = dx || dy;
    const bool held[pad_button_count]{
        button(state.pad, labelled_a), button(state.pad, labelled_b), button(state.pad, labelled_x),
        button(state.pad, labelled_y), left_shoulder,
        button(state.pad, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER), left_trigger && !dpad_held,
        right_trigger && state.right_stick_seen && !dpad_held};
    const auto active = [&](Action action) {
        for (unsigned b = 0; b < pad_button_count; ++b)
            if (held[b] && state.controls.uses(action, PadButton(b))) return true;
        return false;
    };
    const struct { Action action; u16 output; } controls[]{
        {Action::jump, WPAD_BUTTON_A}, {Action::star_bit, WPAD_BUTTON_B}, {Action::camera, WPAD_BUTTON_C},
        {Action::crouch, WPAD_BUTTON_Z}};
    for (const auto& control : controls) if (active(control.action)) raw.button |= control.output;
    const bool spin = active(Action::spin);
    if (spin && !state.spin_held) state.shake.press(time);
    state.spin_held = spin;
    if (button(state.pad, SDL_CONTROLLER_BUTTON_START)) raw.button |= WPAD_BUTTON_PLUS;
    if (button(state.pad, SDL_CONTROLLER_BUTTON_GUIDE)) raw.button |= WPAD_BUTTON_HOME;
    if (!right_trigger && !dpad_moves) {
        const struct { SDL_GameControllerButton input; u16 output; } dpad[]{
            {SDL_CONTROLLER_BUTTON_DPAD_LEFT, WPAD_BUTTON_LEFT}, {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, WPAD_BUTTON_RIGHT},
            {SDL_CONTROLLER_BUTTON_DPAD_UP, WPAD_BUTTON_UP}, {SDL_CONTROLLER_BUTTON_DPAD_DOWN, WPAD_BUTTON_DOWN}};
        for (const auto& mapping : dpad) if (button(state.pad, mapping.input)) raw.button |= mapping.output;
    }
    if (menu) { aim_x += x; aim_y += y; x = y = 0; }
    if ((right_trigger || menu_dpad_aims) && (dx || dy)) { aim_x = float(dx); aim_y = float(dy); }
    else if (dpad_moves && x == 0 && y == 0) { x = float(dx); y = float(dy); }
    const float aim_length = std::hypot(aim_x, aim_y);
    if (aim_length > 1) { aim_x /= aim_length; aim_y /= aim_length; }
    const float length = std::hypot(x, y);
    if (length > 1) { x /= length; y /= length; }
    raw.fsStickX = static_cast<s8>(std::lround(x * 71)); raw.fsStickY = static_cast<s8>(std::lround(y * 71));
    const float speed = (state.sticks > 0 && left_trigger ? .6f : 1.5f) * pointer_speed_scales[pointer_speed() - 1];
    state.pointer_x = std::clamp(state.pointer_x + aim_x * elapsed * speed, -1.f, 1.f);
    state.pointer_y = std::clamp(state.pointer_y + aim_y * elapsed * speed, -1.f, 1.f);
    // Select recentres the pointer; held during a cutscene it fast-forwards or skips it.
    const bool select = button(state.pad, SDL_CONTROLLER_BUTTON_BACK);
    if (select) state.pointer_x = state.pointer_y = 0;
    set_cutscene_skip_held(select);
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
    auto status = impl_->cached;
    // 100 raw units per g, as WPADGetAccGravityUnit reports.
    if (status.dev == WPAD_DEV_FREESTYLE) status.accX = static_cast<s16>(std::lround(impl_->shake.acceleration(time) * 100));
    return status;
}
}
