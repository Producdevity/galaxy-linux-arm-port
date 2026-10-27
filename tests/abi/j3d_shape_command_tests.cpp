#include "compat/native_heap.hpp"
#include "compat/native_j3d_shape.hpp"
#include <JSystem/J3DGraphBase/J3DShapeDraw.hpp>
#include <JSystem/JKernel/JKRExpHeap.hpp>
#include <array>
#include <cstring>
#include <iostream>
#include <stdexcept>
#undef gx
using namespace galaxy;
namespace {
void require(bool value, const char *why) {
    if (!value)
        throw std::runtime_error(why);
}
struct Sink : gx::CommandSink {
    bool draw(const gx::State &, const gx::Draw &, gx::MemoryReader &) override {
        throw std::runtime_error("unexpected shape test draw");
    }
    bool bp_write(const gx::State &, std::uint8_t, std::uint32_t) override { return true; }
    bool invalidate_vertices() override { return true; }
};
void rewrite() {
    constexpr unsigned stride = 5;
    unsigned vertices = 0;
    std::vector<std::uint8_t> input{0xa5}, expected;
    for (unsigned command : {0x80, 0x92, 0x98, 0xa0, 0xa8, 0xb0, 0xb8}) {
        unsigned count = command == 0x98 ? 257 : 3;
        for (auto v : {command, count >> 8, count & 255}) {
            input.push_back(v);
            expected.push_back(v);
        }
        for (unsigned i = 0; i < count; ++i) {
            const std::array<std::uint8_t, 5> vertex{std::uint8_t(3 * (i % 10)), std::uint8_t(i >> 8),
                                                     std::uint8_t(i), 0x12, 0x34};
            input.insert(input.end(), vertex.begin(), vertex.end());
            expected.push_back(vertex[0]);
            expected.push_back(30 + vertex[0]);
            expected.insert(expected.end(), vertex.begin() + 1, vertex.end());
        }
        vertices += count;
    }
    auto source_bytes = input.size() - 1;
    input.resize(input.size() + 32);
    input.push_back(0x5a);
    expected.resize((expected.size() + 31) & ~std::size_t{31});
    auto original = input;
    Sink sink;
    gx::NativeGx context(sink);
    gx::NativeGxBinding binding(context);
    {
        J3DShapeDraw shape(input.data() + 1, input.size() - 2);
        require(shape.countVertex(stride) == vertices, "canonical shape counts, including 257 vertices");
        shape.addTexMtxIndexInDL(stride, 1, 30);
        require(shape.getDisplayListSize() == expected.size(), "expanded shape alignment/size");
        require(!std::memcmp(shape.getDisplayList(), expected.data(), expected.size()),
                "shape expansion changed original attribute bytes/counts");
        require(input == original, "shape expansion mutated source/canaries");
        require(context.source_count() == 1, "expanded shape must retain a single GPU source");
        auto token = context.canonical_address(shape.getDisplayList(), expected.size());
        std::vector<std::uint8_t> wire(expected.size());
        require(token && context.copy(token, wire.data(), wire.size()) && wire == expected,
                "expanded shape GPU source lost canonical bytes");
        shape.addTexMtxIndexInDL(stride + 1, 2, 60);
        require(shape.countVertex(stride + 2) == vertices && context.source_count() == 1,
                "repeated rewrite must replace previous GPU lease");
    }
    require(context.source_count() == 0 && context.error() == gx::NativeError::none,
            "shape destruction must release GPU source before storage");
    for (const auto &bad :
         std::vector<std::vector<std::uint8_t>>{{0x98}, {0x98, 1}, {0x98, 0, 3, 0}, {0x61, 0, 0, 0, 0}}) {
        bool rejected = false;
        try {
            (void)compat::shape_vertex_count({bad.data(), bad.size()}, stride);
        } catch (const assets::AssetError &) {
            rejected = true;
        }
        require(rejected, "truncated or non-vertex shape command accepted");
    }
    for (unsigned offset : {stride + 1, 0xffffffffu}) {
        bool rejected = false;
        try {
            (void)compat::add_shape_texture_matrix({input.data() + 1, source_bytes}, stride, offset, 0);
        } catch (const assets::AssetError &) {
            rejected = true;
        }
        require(rejected, "out-of-stride matrix insertion accepted");
    }
    bool zero = false;
    try {
        (void)compat::shape_vertex_count({}, 0);
    } catch (const assets::AssetError &) {
        zero = true;
    }
    require(zero, "zero stride accepted");
    std::array<std::uint8_t, 32> empty{};
    auto nop = compat::add_shape_texture_matrix({empty.data(), empty.size()}, 1, 0, 30);
    require(nop->bytes.size() == 32 &&
                compat::shape_vertex_count({nop->bytes.data(), nop->bytes.size()}, 2) == 0,
            "empty shape padding");
}
void heap_disposal() {
    alignas(64) static std::array<u8, 1024 * 1024> arena;
    require(compat::configure_heap_arena(arena.data(), arena.size()), "shape heap arena");
    auto *root = JKRExpHeap::createRoot(1, false);
    require(root, "shape root heap");
    Sink sink;
    gx::NativeGx context(sink);
    gx::NativeGxBinding binding(context);
    const auto before = root->getTotalFreeSize();
    for (unsigned pass = 0; pass < 3; ++pass) {
        {
            compat::HeapAllocationScope game(root);
            const std::array<u8, 4> input{0x98, 0, 1, 3};
            auto *shape = new J3DShapeDraw(input.data(), input.size());
            shape->addTexMtxIndexInDL(1, 1, 30);
            require(!JKRHeap::findFromRoot(shape->getDisplayList()),
                    "expanded command payload must not consume the fixed Wii scene heap");
            require(context.source_count() == 1, "arena-owned expanded shape source");
        }
        root->freeAll();
        require(context.source_count() == 0 && root->getTotalFreeSize() == before,
                "heap disposal must release expanded shape GPU sources and storage");
    }
    root->destroy();
    require(compat::reset_heap_arena_configuration(), "shape arena shutdown");
}
void failed_registration() {
    Sink sink;
    gx::NativeLimits limits;
    limits.max_sources = 0;
    gx::NativeGx context(sink, limits);
    gx::NativeGxBinding binding(context);
    std::array<std::uint8_t, 4> input{0x98, 0, 1, 3};
    J3DShapeDraw shape(input.data(), input.size());
    bool failed = false;
    try {
        shape.addTexMtxIndexInDL(1, 1, 30);
    } catch (const assets::AssetError &) {
        failed = true;
    }
    require(failed && shape.getDisplayList() == input.data() && shape.getDisplayListSize() == input.size(),
            "failed registration must preserve previous shape");
}
} // namespace
int main() {
    try {
        rewrite();
        failed_registration();
        heap_disposal();
        std::cout << "native actual J3D shape command tests passed\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
