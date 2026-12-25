#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace galaxy::platform {
// Named as printed in the Nintendo layout: A on the right, B below, X above, Y on the left.
enum class PadButton : unsigned { a, b, x, y, l1, r1, l2, r2 };
constexpr unsigned pad_button_count = 8;
const char* pad_button_name(PadButton button);

// The Wii controls a player can move: Remote A and B, the shake, and Nunchuk C and Z.
enum class Action : unsigned { jump, star_bit, spin, camera, crouch };
constexpr unsigned action_count = 5;
const char* action_name(Action action);

struct ControlMap {
    // A bit for each PadButton, for each Action.
    std::array<std::uint8_t, action_count> buttons{};
    // A and R1 jump, B and R2 fire Star Bits; swap_right exchanges R1 and R2 between the two.
    static ControlMap defaults(bool swap_right = false);
    bool uses(Action action, PadButton button) const { return buttons[unsigned(action)] >> unsigned(button) & 1; }
    // The action's first button in PadButton order, which the game's prompts show.
    PadButton first(Action action) const;
    bool operator==(const ControlMap& other) const { return buttons == other.buttons; }
};

// display= in options.txt: the shape picked from the screen's, the screen's own shape, or a ratio.
struct DisplayChoice {
    enum class Kind { automatic, fill, ratio } kind = Kind::automatic;
    int width = 0, height = 0;
};
// "auto", "fill", or a ratio such as "3:2". False leaves choice unchanged.
bool parse_display(const std::string& value, DisplayChoice& choice);

struct PortOptions {
    ControlMap controls;
    DisplayChoice display;
};
// Reads options.txt in the save directory, or writes a template with every setting commented out
// when it is missing. An unusable line is reported and keeps its default.
PortOptions load_port_options(const char* save_directory, bool swap_right);
// "jump a r1, star_bit b r2, ...", for the log.
std::string describe(const ControlMap& controls);
}
