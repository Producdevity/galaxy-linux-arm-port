#pragma once

namespace galaxy::platform {
// The Wii's TV aspect setting. Set it before the game boots; the game reads it throughout.
void set_widescreen(bool widescreen);

// Port settings, kept in settings.txt in the save directory. Load them before the game boots.
void load_settings(const char* save_directory);

// How far the pointer reaches to collect Star Bits (Petari patch 0196): 1 is the game's own reach,
// 2 to 4 widen it, 5 collects every Star Bit on screen. Changes are saved at once.
constexpr int star_bit_reach_levels = 5;
int star_bit_reach();
void set_star_bit_reach(int level);
}
