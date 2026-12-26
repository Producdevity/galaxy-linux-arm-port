#pragma once

namespace galaxy::platform {
// Logic frames per retrace while Select is held.
constexpr unsigned cutscene_speed = 4;

void set_cutscene_skip_held(bool held) noexcept;
bool cutscene_skip_held() noexcept;
void note_cutscene_frame() noexcept;
// Call once per frame, after the game's update: whether the next frame starts at once and runs
// logic only.
bool plan_fast_forward_frame() noexcept;
}
