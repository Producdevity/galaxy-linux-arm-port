#pragma once

#include <atomic>
#include <cstdint>
#include <thread>

namespace galaxy::platform {
// Game logic runs every retrace; a drawn frame and the logic-only frames after it span `interval()`
// retraces, the shortest whose averaged costs fit. A frame that starts late skips drawing, so game
// speed holds.
class RenderPacer {
public:
    static constexpr unsigned max_interval = 4;
    explicit RenderPacer(unsigned min_interval = 1, std::uint64_t retrace_ns = 16683333) noexcept;
    void set_min_interval(unsigned min_interval) noexcept;
    // on_time is false when the frame starts a retrace or more behind its schedule.
    bool begin_frame(bool on_time) noexcept;
    // Whether the next frame needs the work that only drawing uses. Always true off the thread that
    // begins frames.
    bool prepare_next_frame() noexcept;
    void end_frame(std::uint64_t busy_ns) noexcept;
    // Call on the frame thread after the game's update, before the work that only drawing uses.
    void plan_logic_frame() noexcept;
    unsigned interval() const noexcept { return interval_; }

private:
    bool fits(unsigned interval, double share) const noexcept;
    unsigned min_interval_, interval_;
    double retrace_ns_;
    double drawn_ns_ = 0, logic_ns_ = 0;
    bool drawn_measured_ = false, logic_measured_ = false;
    bool pending_ = false, drawing_ = false, unprepared_ = false, planned_logic_ = false;
    std::atomic<std::thread::id> frame_thread_{};
    unsigned since_draw_ = 0;
    // A shortening undone soon after waits longer next time.
    unsigned headroom_frames_ = 0, headroom_required_ = 60, since_shortened_ = ~0u;
};
RenderPacer& main_render_pacer() noexcept;
}
