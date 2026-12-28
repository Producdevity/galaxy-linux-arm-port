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
        std::fprintf(stderr, "native bloom: %s\n", why);
        std::abort();
    }
}
std::vector<std::string> events;
struct Sink : CommandSink {
    bool draw(const State&, const Draw&, MemoryReader&) override {
        throw std::runtime_error("unexpected synthetic draw");
    }
    bool bp_write(const State&, std::uint8_t address, std::uint32_t) override {
        if (address == 0x41) events.push_back("blend");
        return true;
    }
    bool invalidate_vertices() override { return true; }
};
struct Bloom : EfbBloomBackend {
    EfbBloom last;
    void begin_bloom() override { events.push_back("begin"); }
    void end_bloom(const EfbBloom& value) override {
        events.push_back("end");
        last = value;
    }
};
template <class F> void rejects(F action, const char* why) {
    bool failed = false;
    try {
        action();
    } catch (const std::logic_error&) {
        failed = true;
    }
    require(failed, why);
}
void ordered(NativeGx& context, Bloom& bloom) {
    events.clear();
    GXSetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
    begin_bound_bloom();
    require(bound_bloom_open(), "begin opens the bloom");
    rejects([] { begin_bound_bloom(); }, "blooms do not nest");
    rejects([&] { context.set_bloom_backend(nullptr); }, "the backend stays while a bloom is open");
    GXSetBlendMode(GX_BM_BLEND, GX_BL_ONE, GX_BL_ONE, GX_LO_CLEAR);
    EfbBloom parameters;
    parameters.intensity = 77;
    parameters.level2[35] = {{0.25f, -0.5f}};
    end_bound_bloom(parameters);
    require(!bound_bloom_open(), "end closes the bloom");
    context.drain();
    require((events == std::vector<std::string>{"blend", "begin", "blend", "end"}),
            "bloom calls follow the commands before them");
    require(bloom.last.intensity == 77 && bloom.last.level2[35][1] == -0.5f, "parameters reach the backend");
}
}
int main() {
    Sink sink;
    {
        NativeGx context(sink);
        NativeGxBinding binding(context);
        require(!bound_bloom_available(), "no backend, no host bloom");
        rejects([] { begin_bound_bloom(); }, "begin requires a backend");
    }
    {
        Bloom bloom;
        NativeGx context(sink);
        NativeGxBinding binding(context);
        context.set_bloom_backend(&bloom);
        require(bound_bloom_available(), "a backend enables host bloom");
        rejects([] { end_bound_bloom({}); }, "end requires a begin");
        ordered(context, bloom);
        context.start_worker([] {}, [] {});
        ordered(context, bloom);
        context.stop_worker();
    }
    std::puts("native bloom availability, pairing, ordering and parameters passed");
}
