#pragma once

namespace galaxy::platform {
constexpr unsigned fast_forward_frames_per_retrace = 4;

void set_cutscene_skip_held(bool held) noexcept;
bool cutscene_skip_held() noexcept;
void note_cutscene_frame() noexcept;
// Call after the game's update: whether the next frame starts at once and runs logic only.
bool plan_fast_forward_frame() noexcept;
}
