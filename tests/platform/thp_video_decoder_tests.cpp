#include "compat/native_heap.hpp"
#include "platform/thp_video_decoder.hpp"
#include <JSystem/JKernel/JKRExpHeap.hpp>
#include <array>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <vector>
using namespace galaxy;
namespace {
void check(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
struct Planes {
    std::array<std::vector<std::uint8_t>, 3> storage;
    std::array<platform::ThpPlane, 3> planes;
    Planes(unsigned w, unsigned h) {
        for (unsigned i = 0; i < 3; ++i) {
            const auto n = std::size_t(w >> (i != 0)) * (h >> (i != 0));
            storage[i].assign(n + 64, 0xa9);
            planes[i] = {storage[i].data() + 32, n};
        }
    }
    void canaries() const {
        for (const auto &p : storage)
            for (unsigned i = 0; i < 32; ++i)
                check(p[i] == 0xa9 && p[p.size() - 1 - i] == 0xa9, "THP plane bounds");
    }
};
template <class F> void rejects(F fn) {
    bool threw = false;
    try {
        fn();
    } catch (const assets::AssetError &) {
        threw = true;
    }
    check(threw, "invalid THP input must reject");
}
std::uint64_t digest(const Planes &planes) {
    std::uint64_t h = 14695981039346656037ull;
    for (const auto &p : planes.planes)
        for (std::size_t i = 0; i < p.size; ++i) {
            h ^= p.data[i];
            h *= 1099511628211ull;
        }
    return h;
}
void bounds() {
    platform::ThpVideoDecoder decoder;
    Planes out(16, 8);
    const std::array<std::uint8_t, 4> invalid{{1, 2, 3, 4}};
    auto decode = [&](assets::ByteView input, unsigned w, unsigned h, std::array<platform::ThpPlane, 3> p) {
        decoder.decode(input, w, h, p);
    };
    rejects([&] { decode({invalid.data(), invalid.size()}, 0, 8, out.planes); });
    rejects([&] { decode({invalid.data(), invalid.size()}, 16, 7, out.planes); });
    rejects([&] { decode({invalid.data(), invalid.size()}, 1040, 8, out.planes); });
    rejects([&] { decode({}, 16, 8, out.planes); });
    rejects([&] { decode({invalid.data(), 4 * 1024 * 1024 + 1}, 16, 8, out.planes); });
    for (unsigned i = 0; i < 3; ++i) {
        auto p = out.planes;
        p[i].size = 0;
        rejects([&] { decode({invalid.data(), invalid.size()}, 16, 8, p); });
    }
    rejects([&] { decode({invalid.data(), invalid.size()}, 16, 8, out.planes); });
    decoder.reset();
    out.canaries();
    for (const auto &p : out.storage)
        for (auto value : p)
            check(value == 0xa9, "failed frame must not publish output");
}
void movie(const char *name, const char *dump, JKRExpHeap *heap) {
    std::ifstream file(name, std::ios::binary);
    check(bool(file), "open original movie");
    std::array<std::uint8_t, 96> header{};
    file.read(reinterpret_cast<char *>(header.data()), header.size());
    check(file.gcount() == 96, "original movie metadata");
    assets::ByteView h(header.data(), header.size());
    check(h.be32(0) == 0x54485000 && h.be32(48) == 2 && h.u8(52) == 0 && h.u8(53) == 1,
          "original video/audio component ordering");
    const auto w = h.be32(68), height = h.be32(72);
    Planes out(w, height);
    auto offset = h.be32(40), size = h.be32(24);
    std::unique_ptr<platform::ThpVideoDecoder> decoder;
    {
        compat::HeapAllocationScope game(heap);
        decoder = std::make_unique<platform::ThpVideoDecoder>();
    }
    // The decoder itself is game-owned; its persistent codec state must stay outside that arena.
    for (unsigned frame = 0; frame < 5; ++frame) {
        std::vector<std::uint8_t> packet(size);
        file.seekg(offset);
        file.read(reinterpret_cast<char *>(packet.data()), packet.size());
        check(std::size_t(file.gcount()) == packet.size(), "original frame extent");
        assets::ByteView bytes(packet.data(), packet.size());
        const auto length = bytes.be32(8);
        const auto video = bytes.subview(16, length);
        decoder->decode(video, w, height, out.planes);
        out.canaries();
        std::printf("THP_FRAME frame=%u size=%ux%u fnv64=%016llx\n", frame, w, height, (unsigned long long)digest(out));
        if (frame == 0 && dump) {
            std::ofstream output(dump, std::ios::binary);
            for (const auto &p : out.planes)
                output.write(reinterpret_cast<const char *>(p.data), p.size);
            check(bool(output), "write tiled frame proof");
        }
        if (frame == 1)
            decoder->reset();
        offset += size;
        size = bytes.be32(0);
    }
    decoder.reset();
    check(heap->check(), "native decoder heap ownership");
}
} // namespace
int main(int argc, char **argv) {
    try {
        alignas(64) static std::array<std::uint8_t, 2 << 20> arena;
        check(compat::configure_heap_arena(arena.data(), arena.size()), "THP test arena");
        auto *heap = JKRExpHeap::createRoot(1, false);
        check(heap, "THP test heap");
        alignas(platform::ThpVideoDecoder) std::array<unsigned char, sizeof(platform::ThpVideoDecoder)> state;
        const auto free = heap->getTotalFreeSize();
        platform::ThpVideoDecoder *initial;
        {
            compat::HeapAllocationScope game(heap);
            initial = new (state.data()) platform::ThpVideoDecoder;
        }
        check(heap->getTotalFreeSize() == free, "codec initialization must not consume the transient game heap");
        heap->freeAll();
        initial->reset();
        initial->~ThpVideoDecoder();
        bounds();
        if (argc >= 2)
            movie(argv[1], argc == 3 ? argv[2] : nullptr, heap);
        else
            check(argc == 1, "usage: thp_test [movie [tiled_dump]]");
        heap->destroy();
        check(compat::reset_heap_arena_configuration(), "THP test shutdown");
        std::puts("native THP video contracts passed");
    } catch (const std::exception &e) {
        std::fprintf(stderr, "THP video: %s\n", e.what());
        return 1;
    }
}
