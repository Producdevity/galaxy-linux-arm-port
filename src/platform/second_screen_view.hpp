#pragma once
#include "platform/second_screen_status.hpp"
#include <memory>
#include <string>

namespace galaxy::platform::second_screen {
// Use it on one thread with a GLES 3 context current.
class View {
public:
    explicit View(std::string gamedata);
    ~View();
    void draw(unsigned width, unsigned height, const Status* status);

private:
    struct Impl;
    std::string gamedata_;
    std::unique_ptr<Impl> impl_;
    bool failed_ = false;
};
}
