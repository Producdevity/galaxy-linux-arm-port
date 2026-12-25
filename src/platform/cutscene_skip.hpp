#pragma once

namespace galaxy::platform {
// Holding Select fast-forwards in-engine cutscenes at this many logic frames per retrace, and skips
// movies.
constexpr unsigned cutscene_speed = 4;

// Called with each controller sample.
void set_cutscene_skip_held(bool held) noexcept;
bool cutscene_skip_held() noexcept;
// Called for each logic frame that runs an in-engine cutscene.
void note_cutscene_frame() noexcept;
// Call once per frame, after the game's update: whether the next frame starts at once and runs
// logic only. While a cutscene runs and the skip button is held, up to cutscene_speed - 1 frames in
// a row do.
bool plan_fast_forward_frame() noexcept;
}
