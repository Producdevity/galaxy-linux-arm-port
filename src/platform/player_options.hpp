#pragma once
#include <atomic>

namespace galaxy::platform::player_options {
enum RightStick { right_stick_pointer, right_stick_camera };
inline std::atomic<int> right_stick{right_stick_pointer};
inline std::atomic<bool> camera_invert_x{false}, aim_invert_y{false};
}
