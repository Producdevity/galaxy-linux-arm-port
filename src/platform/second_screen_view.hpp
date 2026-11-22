#pragma once
#include "platform/second_screen_frame.hpp"
#include "platform/second_screen_status.hpp"
#include <memory>
#include <string>

namespace galaxy::platform::second_screen {
// Draws the pause menu's status plates from the disc's own layout, fonts and icons
// over the game frame (second_screen.md). Use it on one thread with a GLES 3 context current.
class View {
public:
    // gamedata holds files/LayoutData; nothing is read before the first draw.
    explicit View(std::string gamedata);
    ~View();
    // Draws into the bound framebuffer of width x height; no status leaves it as cleared. A frame
    // without a texture leaves the backdrop black.
    void draw(unsigned width, unsigned height, const Status* status, const FrameCopy::Image& frame);

private:
    struct Impl;
    std::string gamedata_;
    std::unique_ptr<Impl> impl_;
    bool failed_ = false;
};
}
