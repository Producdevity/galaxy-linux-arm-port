#pragma once
#include <cstdint>
#include <mutex>

namespace galaxy::platform::second_screen {
// Downscaled copies of the presented game frame for the second screen's backdrop (second_screen.md).
// capture runs on the game's GL thread, acquire on the screen thread; the two contexts share objects.
class FrameCopy {
public:
    static constexpr unsigned width = 320, height = 240;
    struct Image {
        unsigned texture = 0;
        float aspect = 0;
    };

    // After the frame and the overlay are drawn into the default framebuffer, before the swap. Records
    // GL commands only; the swap flushes them. A copy in mid-frame would make Mali reload the framebuffer.
    void capture(int source_width, int source_height);
    // The newest copy the GPU has finished, or texture 0. It stays untouched until the next acquire.
    Image acquire();

private:
    static constexpr int slots = 3;
    std::mutex lock_;
    unsigned textures_[slots]{}, framebuffers_[slots]{};
    float aspects_[slots]{};
    void* pending_fence_ = nullptr;
    int pending_ = -1, ready_ = -1;
};
}
