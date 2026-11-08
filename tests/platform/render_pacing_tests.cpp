#include "platform/render_pacing.hpp"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

using galaxy::platform::RenderPacer;
namespace {
void require(bool value, const char* why) {
    if (!value) { std::fprintf(stderr, "render pacing: %s\n", why); std::abort(); }
}
constexpr std::uint64_t ms = 1000000;
// Runs frames that start on time and costs drawn and logic-only frames as given; returns
// the drawn ('D') and logic-only ('-') pattern.
std::string run(RenderPacer& pacer, unsigned frames, std::uint64_t drawn, std::uint64_t logic) {
    std::string pattern;
    for (unsigned i = 0; i < frames; ++i) {
        const bool draw = pacer.begin_frame(true);
        pattern += draw ? 'D' : '-';
        pacer.end_frame(draw ? drawn : logic);
    }
    return pattern;
}
}

int main() {
    {
        RenderPacer pacer;
        require(run(pacer, 120, 10 * ms, 6 * ms) == std::string(120, 'D') && pacer.interval() == 1,
                "frames that fit draw every retrace");
    }
    {
        RenderPacer pacer;
        run(pacer, 8, 20 * ms, 8 * ms);
        require(pacer.interval() == 2, "a drawn frame over one retrace lengthens the interval");
        const auto steady = run(pacer, 120, 20 * ms, 8 * ms);
        for (std::size_t i = 0; i < steady.size(); ++i)
            require(steady[i] == (steady[0] == 'D' ? "D-" : "-D")[i % 2], "a fitting interval keeps a steady cadence");
    }
    {
        RenderPacer pacer;
        run(pacer, 60, 31 * ms, 13 * ms);
        require(pacer.interval() == RenderPacer::max_interval, "costs beyond every interval keep the longest");
        const auto steady = run(pacer, 40, 31 * ms, 13 * ms);
        require(steady.find("DD") == std::string::npos && steady.find("D-D") == std::string::npos &&
                steady.find("D--D") == std::string::npos && steady.find("D----") == std::string::npos &&
                steady.find("D---D") != std::string::npos, "the longest interval draws one frame in four");
    }
    {
        RenderPacer pacer;
        run(pacer, 8, 20 * ms, 8 * ms);
        require(pacer.interval() == 2, "interval before the late frame");
        while (!pacer.begin_frame(true)) pacer.end_frame(8 * ms);
        pacer.end_frame(20 * ms);
        require(!pacer.begin_frame(true), "the frame after a draw runs logic only");
        pacer.end_frame(8 * ms);
        require(!pacer.begin_frame(false), "a late frame skips drawing");
        pacer.end_frame(8 * ms);
        require(!pacer.begin_frame(false), "a second late frame skips drawing");
        pacer.end_frame(8 * ms);
        require(pacer.begin_frame(false), "the fourth frame draws even when late");
        pacer.end_frame(20 * ms);
    }
    {
        RenderPacer pacer;
        run(pacer, 8, 20 * ms, 8 * ms);
        unsigned frames = 0;
        while (pacer.interval() == 2 && frames < 1000) { run(pacer, 1, 12 * ms, 4 * ms); ++frames; }
        require(pacer.interval() == 1 && frames >= 60 && frames < 120, "headroom shortens the interval after a second");
        run(pacer, 8, 20 * ms, 8 * ms);
        require(pacer.interval() == 2, "a shortening that no longer fits is undone");
        frames = 0;
        while (pacer.interval() == 2 && frames < 1000) { run(pacer, 1, 12 * ms, 4 * ms); ++frames; }
        require(pacer.interval() == 1 && frames >= 120, "an undone shortening waits longer the next time");
    }
    {
        RenderPacer pacer;
        run(pacer, 120, 10 * ms, 6 * ms);
        pacer.begin_frame(true);
        pacer.end_frame(1000 * ms);
        require(run(pacer, 60, 10 * ms, 6 * ms) == std::string(60, 'D') && pacer.interval() == 1,
                "one stall does not change the cadence");
    }
    {
        RenderPacer pacer(2);
        require(run(pacer, 60, 5 * ms, 3 * ms).find("DD") == std::string::npos && pacer.interval() == 2,
                "the configured minimum interval holds");
    }
    {
        RenderPacer pacer;
        pacer.end_frame(1000 * ms);
        require(run(pacer, 10, 10 * ms, 6 * ms) == std::string(10, 'D'), "an end without a begun frame is ignored");
        pacer.begin_frame(true);
        pacer.end_frame(10 * ms);
        pacer.end_frame(1000 * ms);
        require(run(pacer, 10, 10 * ms, 6 * ms) == std::string(10, 'D'), "a second end for one frame is ignored");
    }
    {
        RenderPacer pacer(2);
        require(!pacer.begin_frame(true) && pacer.prepare_next_frame(), "the frame before a draw is prepared");
        require(pacer.begin_frame(true) && !pacer.prepare_next_frame(), "a drawn frame at interval 2 skips preparation");
        require(!pacer.begin_frame(true) && pacer.prepare_next_frame() && pacer.begin_frame(true),
                "preparation resumes for the frame before the next draw");
    }
    {
        // Cheap frames shorten the interval from 2 to 1; a frame after a skipped preparation
        // never draws, including the first one after the shortening.
        RenderPacer pacer;
        run(pacer, 8, 20 * ms, 8 * ms);
        bool unprepared = false, shortened = false;
        for (unsigned i = 0; i < 400; ++i) {
            const bool draw = pacer.begin_frame(true);
            require(!(unprepared && draw), "a frame after a skipped preparation does not draw");
            unprepared = !pacer.prepare_next_frame();
            pacer.end_frame(draw ? 12 * ms : 4 * ms);
            shortened |= pacer.interval() == 1;
        }
        require(shortened, "the interval shortened during the preparation test");
    }
    {
        RenderPacer pacer(2);
        pacer.begin_frame(true);
        pacer.begin_frame(true);
        bool other = false;
        std::thread([&] { other = pacer.prepare_next_frame(); }).join();
        require(other && !pacer.prepare_next_frame(), "only the frame thread skips preparation");
    }
    {
        RenderPacer pacer;
        run(pacer, 60, 10 * ms, 6 * ms);
        for (unsigned i = 0; i < 30; ++i) {
            pacer.plan_logic_frame();
            require(!pacer.prepare_next_frame(), "a planned logic-only frame skips preparation");
            require(!pacer.begin_frame(true), "a planned logic-only frame does not draw");
            pacer.end_frame(1000 * ms);
        }
        require(pacer.interval() == 1 && run(pacer, 10, 10 * ms, 6 * ms) == std::string(10, 'D'),
                "planned logic-only frames leave the cadence and the averages as they were");
    }
    {
        RenderPacer pacer(2);
        pacer.begin_frame(true);
        require(pacer.begin_frame(true), "the cadence draws before the planned frame");
        pacer.plan_logic_frame();
        require(!pacer.begin_frame(true), "the planned frame runs logic only");
        require(!pacer.prepare_next_frame() && !pacer.begin_frame(true), "the cadence resumes where it was");
        require(pacer.prepare_next_frame() && pacer.begin_frame(true), "and draws at its turn");
    }
    std::puts("render pacing contracts passed");
}
