#include "graphics/native_gx_sdk.hpp"
#include <revolution/gx.h>
#undef gx
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <vector>
using namespace galaxy::gx;
using namespace starlet::gx;
namespace {
void require(bool value, const char* why) {
    if (!value) {
        std::fprintf(stderr, "native alpha fill: %s\n", why);
        std::abort();
    }
}
std::vector<std::string> events;
struct Sink : CommandSink {
    bool draw(const State&, const Draw&, MemoryReader&) override {
        throw std::runtime_error("unexpected synthetic draw");
    }
    bool bp_write(const State&, std::uint8_t address, std::uint32_t) override {
        require(address == 0x41, "only observed registers reach the sink");
        events.push_back("blend");
        return true;
    }
    bool observes_bp(std::uint8_t address) const override { return address == 0x41; }
    bool invalidate_vertices() override { return true; }
};
struct Fill : EfbAlphaFillBackend {
    bool available = true;
    EfbAlphaFill last;
    bool fills_by_alpha() const override { return available; }
    void fill_by_alpha(const EfbAlphaFill& value) override {
        events.push_back("fill");
        last = value;
    }
};
void rejects(const char* why) {
    bool failed = false;
    try {
        fill_bound_by_alpha({});
    } catch (const std::logic_error&) {
        failed = true;
    }
    require(failed && !bound_fills_by_alpha(), why);
}
void ordered(NativeGx& context, Fill& fill) {
    events.clear();
    GXSetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
    fill_bound_by_alpha({{1, 2, 3, 4}, 5});
    GXSetBlendMode(GX_BM_BLEND, GX_BL_ONE, GX_BL_ONE, GX_LO_CLEAR);
    fill_bound_by_alpha({{1, 2, 3, 128}, 1});
    context.drain();
    require((events == std::vector<std::string>{"blend", "fill", "blend", "fill"}),
            "fills follow the commands before them");
    require(fill.last.color[3] == 128 && fill.last.threshold == 1, "parameters reach the backend");
}
}
int main() {
    Sink sink;
    {
        NativeGx context(sink);
        NativeGxBinding binding(context);
        rejects("a fill requires a backend");
    }
    {
        Fill fill;
        NativeGx context(sink);
        NativeGxBinding binding(context);
        context.set_alpha_fill_backend(&fill);
        fill.available = false;
        rejects("a backend may lack the fill");
        fill.available = true;
        ordered(context, fill);
        context.start_worker([] {}, [] {});
        ordered(context, fill);
        context.stop_worker();
    }
    std::puts("native alpha fill availability, ordering and parameters passed");
}
