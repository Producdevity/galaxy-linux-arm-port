#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace galaxy::platform {
enum class PadButton : unsigned { a, b, x, y, l1, r1, l2, r2 };
constexpr unsigned pad_button_count = 8;
const char* pad_button_name(PadButton button);

enum class Action : unsigned { jump, star_bit, spin, camera, crouch };
constexpr unsigned action_count = 5;
const char* action_name(Action action);

struct ControlMap {
    std::array<std::uint8_t, action_count> buttons{};
    static ControlMap defaults(bool swap_right = false);
    bool uses(Action action, PadButton button) const { return buttons[unsigned(action)] >> unsigned(button) & 1; }
    PadButton first(Action action) const;
    bool operator==(const ControlMap& other) const { return buttons == other.buttons; }
};

struct DisplayChoice {
    enum class Kind { automatic, fill, ratio } kind = Kind::automatic;
    int width = 0, height = 0;
};
bool parse_display(const std::string& value, DisplayChoice& choice);

struct PortOptions {
    ControlMap controls;
    DisplayChoice display;
};
PortOptions load_port_options(const char* save_directory, bool swap_right);
std::string describe(const ControlMap& controls);
}
