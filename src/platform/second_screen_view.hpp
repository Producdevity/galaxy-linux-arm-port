#pragma once
#include "platform/second_screen_status.hpp"
#include <memory>
#include <string>

namespace galaxy::platform::second_screen {
// Draws the pause menu's status plates and the missions from the disc's own layout, fonts and
// icons, over the star select's sky. Use it on one thread with a GLES 3 context current.
class View {
public:
    // gamedata holds files/LayoutData; nothing is read before the first draw.
    explicit View(std::string gamedata);
    ~View();
    // With no status, only the sky.
    void draw(unsigned width, unsigned height, const Status* status);

private:
    struct Impl;
    std::string gamedata_;
    std::unique_ptr<Impl> impl_;
    bool failed_ = false;
};
}
