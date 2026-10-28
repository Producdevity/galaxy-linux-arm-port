#include "graphics/gx_texture.hpp"
#include "graphics/texture_copy.hpp"

#include <cstring>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>

using namespace galaxy::gx;
namespace {
void require(bool condition, const std::string& message) { if (!condition) throw std::runtime_error(message); }
struct Memory final : MemoryReader {
    std::vector<std::uint8_t> bytes;
    bool copy(std::uint32_t address, std::uint8_t* destination, std::size_t size) override {
        if (address != 0x10000 || size > bytes.size()) return false;
        std::memcpy(destination, bytes.data(), size); return true;
    }
};
struct Sink final : CommandSink {
    bool draw(const State&, const Draw&, MemoryReader&) override { return true; }
    bool bp_write(const State&, std::uint8_t, std::uint32_t) override { return true; }
    bool invalidate_vertices() override { return true; }
};
// Decodes encoded copy bytes through the ordinary texture path.
std::vector<std::uint8_t> sample(const TextureCopy& p, const std::vector<std::uint8_t>& bytes) {
    Memory memory; memory.bytes = bytes; Sink sink; Decoder decoder(memory, sink);
    auto bp = [&](unsigned reg, std::uint32_t value) {
        require(decoder.write_u8(0x61) && decoder.write_u32((reg << 24) | value), "bp");
    };
    bp(0x80, 0); bp(0x84, 0);
    bp(0x88, unsigned(p.destination_width() - 1) | (unsigned(p.destination_height() - 1) << 10) | (texture_copy_sample_format(p) << 20));
    bp(0x94, 0x10000 >> 5);
    const auto captured = capture_texture(decoder.state(), 0, memory);
    require(bool(captured), captured.message);
    return captured.snapshot->levels()[0].rgba;
}
void formats() {
    std::mt19937 random(7);
    unsigned cases = 0;
    for (unsigned format : {1u, 4u, 5u, 6u, 7u, 8u, 9u, 10u}) for (unsigned variant = 0; variant < 3; ++variant)
    for (bool half : {false, true}) for (bool rgba6 : {false, true}) {
        TextureCopy p;
        p.format = format; p.half_scale = half; p.rgba6 = rgba6;
        p.luminance = format == 1 && variant != 2; p.depth = format == 1 && variant == 2;
        p.x = 8; p.y = 4; p.width = 24 + 8 * variant; p.height = 12 + 4 * variant;
        const auto tile_bytes = format == 6 ? 64u : 32u, tile_width = format == 1 || format >= 7 ? 8u : 4u;
        p.stride = ((p.destination_width() + tile_width - 1) / tile_width) * tile_bytes + 32 * variant;
        std::vector<std::uint8_t> rgba(std::size_t(p.width) * p.height * 4);
        for (auto& v : rgba) v = static_cast<std::uint8_t>(random());
        if (rgba6) for (auto& v : rgba) v = static_cast<std::uint8_t>((v & 0xfc) | (v >> 6));
        const auto size = texture_copy_bytes(p);
        std::vector<std::uint8_t> encoded(size + 64, 0x5a), stored(size + 64, 0x5a);
        encode_texture_copy(p, {rgba.data(), rgba.size()}, encoded.data(), encoded.size());
        const auto decoded = decode_texture_copy(p, {rgba.data(), rgba.size()});
        store_texture_copy(p, {decoded.data(), decoded.size()}, stored.data(), stored.size());
        const auto name = "format " + std::to_string(format) + " variant " + std::to_string(variant) +
                          " half " + std::to_string(half) + " rgba6 " + std::to_string(rgba6);
        require(stored == encoded, name + ": stored bytes differ from encoder");
        // Sampling sees the copy as a texture only when its stride is the natural tile-row size.
        if (variant == 0) require(sample(p, encoded) == decoded, name + ": decoded texels differ from texture sampling");
        ++cases;
    }
    require(cases == 96, "case count");
}
}

int main() {
    try { formats(); }
    catch (const std::exception& error) { std::cerr << "texture_copy_resident_tests: " << error.what() << '\n'; return 1; }
    std::cout << "resident texture-copy model matches encoder and sampler\n";
}
