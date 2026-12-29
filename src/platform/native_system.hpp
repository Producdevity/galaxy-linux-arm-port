#pragma once

namespace galaxy::platform {
// Set it before the game boots.
void set_widescreen(bool widescreen);
// In the game's screen units. Petari patch 0205 narrows the 16:9 screen for shapes down to 4:3.
constexpr int screen_height = 456, screen_width_4_3 = 608, screen_width_16_9 = 832;
void set_wide_screen_width(int units);
int wide_screen_width();

// Call before the game boots.
void load_settings(const char* save_directory);

// Petari patch 0196: 1 is the game's own reach, 5 collects every Star Bit on screen.
constexpr int star_bit_reach_levels = 5;
int star_bit_reach();
void set_star_bit_reach(int level);

constexpr int pointer_speed_levels = 5, default_pointer_speed = 3;
int pointer_speed();
void set_pointer_speed(int level);

// The USA disc holds the first three. The game loads its text at boot, so a change shows at the
// next start.
enum class Language { english, spanish, french, german, italian };
constexpr int language_count = 5;
Language language();
Language next_language();
void set_next_language(Language value);

// Call after load_settings: a saved language this disc lacks becomes English.
void find_languages(const char* gamedata);
bool european_disc();
Language language_after(Language value);
const char* language_folder();

bool swap_right_buttons();
bool swap_left_buttons();
}
