#pragma once
#include <cstdint>

// What the second screen shows and how its touch reaches the game. The game publishes the pause
// menu's figures from GameScene, the screen thread reads them, and the input layer reads touch.
// Thread-safe.
namespace galaxy::platform::second_screen {
constexpr unsigned name_units = 96, label_units = 16, mission_slots = 7;

struct Status {
    bool luigi = false, hide_scenario = false;
    std::int32_t stars = 0, lives = 0, coins = 0, star_bits = 0;
    // Bit i: PauseMenu's ShaStar[A + i] shows; its PicStar[A + i] shows too (an owned star).
    std::uint8_t star_shadows = 0, star_pictures = 0;
    float star_frame = 0;
    // Message units as the game stores them, tags included, each terminated.
    char16_t title[name_units]{}, scenario[name_units]{};
    char16_t star_label[label_units]{}, player_label[label_units]{}, coin_label[label_units]{}, piece_label[label_units]{};
    // The missions the star select shows, in its order. Bit i of mission_owned: row i has its star.
    std::uint8_t missions = 0, mission_owned = 0, mission_current = 0xff;
    // In a purple coin mission, else -1.
    std::int16_t purple_coins = -1;
    char16_t mission_names[mission_slots][name_units]{};
    bool operator==(const Status& other) const noexcept;
};

// True while a second screen is open; the game publishes only then.
bool wanted() noexcept;
// changed runs on whichever thread changes what the screen shows.
void open(void (*changed)()) noexcept;
void publish(const Status& status) noexcept;
// Copies the status when one is current; false shows the screen empty.
bool current(Status& status) noexcept;
// Call once per presented frame: drops a status nobody republished for max_age_ns (the game left
// GameScene).
void expire(std::uint64_t max_age_ns) noexcept;

// x and y in 0..1 from the second screen's top left.
void touch(bool down, float x, float y) noexcept;
struct Touch {
    bool down = false;
    float x = 0, y = 0;
    // Counts of touch-downs and short, still taps, so a touch that ends between two input polls is
    // still seen.
    std::uint32_t downs = 0, taps = 0;
};
Touch touch_state() noexcept;
}
