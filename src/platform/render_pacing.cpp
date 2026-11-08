#include "platform/render_pacing.hpp"
#include <algorithm>

namespace galaxy::platform {
namespace {
// Shares of the interval's retraces a cycle's averaged cost may use. Below a whole
// interval, late frames catch up within it; shortening needs slack for frame-to-frame
// variation in the shorter one.
constexpr double stay_share = 1.0, shorten_share = 0.9;
constexpr unsigned initial_headroom = 60, longest_headroom = 480;
}

RenderPacer::RenderPacer(unsigned min_interval, std::uint64_t retrace_ns) noexcept
    : min_interval_(std::clamp(min_interval, 1u, max_interval)), interval_(min_interval_),
      retrace_ns_(static_cast<double>(retrace_ns)) {}

void RenderPacer::set_min_interval(unsigned min_interval) noexcept {
    min_interval_ = std::clamp(min_interval, 1u, max_interval);
    interval_ = std::max(interval_, min_interval_);
}

bool RenderPacer::begin_frame(bool on_time) noexcept {
    frame_thread_.store(std::this_thread::get_id(), std::memory_order_relaxed);
    if (planned_logic_) {
        // The cadence frame after this one is prepared by this frame, not the one before.
        planned_logic_ = unprepared_ = drawing_ = pending_ = false;
        return false;
    }
    const bool prepared = !unprepared_;
    unprepared_ = false;
    since_draw_ = std::min(since_draw_ + 1, max_interval);
    drawing_ = prepared && since_draw_ >= interval_ && (on_time || since_draw_ == max_interval);
    if (drawing_) since_draw_ = 0;
    pending_ = true;
    return drawing_;
}

bool RenderPacer::prepare_next_frame() noexcept {
    if (frame_thread_.load(std::memory_order_relaxed) != std::this_thread::get_id()) return true;
    if (planned_logic_) return false;
    if (std::min(since_draw_ + 1, max_interval) >= interval_) return true;
    unprepared_ = true;
    return false;
}

void RenderPacer::plan_logic_frame() noexcept { planned_logic_ = true; }

RenderPacer& main_render_pacer() noexcept {
    static RenderPacer pacer;
    return pacer;
}

bool RenderPacer::fits(unsigned interval, double share) const noexcept {
    // Before any logic-only frame is measured, a drawn frame bounds its cost.
    const double logic = logic_measured_ ? logic_ns_ : drawn_ns_;
    return drawn_ns_ + (interval - 1) * logic <= interval * retrace_ns_ * share;
}

void RenderPacer::end_frame(std::uint64_t busy_ns) noexcept {
    if (!pending_) return;
    pending_ = false;
    auto& average = drawing_ ? drawn_ns_ : logic_ns_;
    auto& measured = drawing_ ? drawn_measured_ : logic_measured_;
    // One stall (a load, a shader build) raises an average by at most an eighth of itself;
    // a lasting change still reaches it within a few frames.
    double busy = std::min(static_cast<double>(busy_ns), max_interval * retrace_ns_);
    if (measured) busy = std::min(busy, std::max(2 * average, retrace_ns_));
    average = measured ? average + (busy - average) / 8 : busy;
    measured = true;
    if (!drawn_measured_) return;
    if (since_shortened_ != ~0u) ++since_shortened_;

    // Lengthening one step a frame measures the logic-only frames each step adds.
    if (!fits(interval_, stay_share)) {
        if (interval_ == max_interval) { headroom_frames_ = 0; return; }
        ++interval_;
        headroom_required_ = since_shortened_ < 2 * headroom_required_
            ? std::min(headroom_required_ * 2, longest_headroom) : initial_headroom;
        headroom_frames_ = 0;
        since_shortened_ = ~0u;
        return;
    }
    if (interval_ > min_interval_ && fits(interval_ - 1, shorten_share)) {
        if (++headroom_frames_ < headroom_required_) return;
        --interval_;
        since_shortened_ = 0;
    }
    headroom_frames_ = 0;
}
}
