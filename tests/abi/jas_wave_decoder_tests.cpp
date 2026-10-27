#include "platform/jas_wave_decoder.hpp"
#include <JSystem/JAudio2/JASDSPInterface.hpp>
#include <cstdio>
#include <stdexcept>
using namespace galaxy::platform;
using galaxy::assets::ByteView;
namespace {
void require(bool ok, const char* why) { if (!ok) throw std::runtime_error(why); }
template<class F> void rejects(F action) {
    bool rejected = false;
    try { action(); } catch (const galaxy::assets::AssetError&) { rejected = true; }
    require(rejected, "invalid encoded block was admitted");
}
void pcm() {
    for (unsigned value = 0; value < 65536; ++value) {
        const std::uint8_t bytes[]{std::uint8_t(value >> 8), std::uint8_t(value)};
        const auto block = decode_jas_wave_block(3, {bytes,2}, {123,-456});
        const int expected = value < 32768 ? int(value) : int(value) - 65536;
        require(block.count == 1 && block.bytes == 2 && block.samples[0] == expected,
                "PCM16 complete signed BE domain");
        require(block.history.newest == 123 && block.history.older == -456, "PCM preserves unrelated AFC history");
    }
    for (unsigned value = 0; value < 256; ++value) {
        const std::uint8_t byte = value;
        const auto block = decode_jas_wave_block(2, {&byte,1}, {});
        const int expected = (value < 128 ? int(value) : int(value) - 256) * 256;
        require(block.count == 1 && block.bytes == 1 && block.samples[0] == expected,
                "PCM8 complete signed domain");
    }
    const std::uint8_t byte = 1;
    rejects([&]{decode_jas_wave_block(2, {}, {});});
    rejects([&]{decode_jas_wave_block(3, {&byte,1}, {});});
    for (unsigned format : {1u,4u,5u,6u,7u,255u})
        rejects([&]{decode_jas_wave_block(format, {&byte,1}, {});});
}
void afc() {
    const ByteView table(JASDsp::DSPADPCM_FILTER, sizeof(JASDsp::DSPADPCM_FILTER));
    std::array<std::uint8_t,9> encoded{0,0x01,0x23,0x45,0x67,0x89,0xab,0xcd,0xef};
    const auto original = encoded;
    auto block = decode_jas_wave_block(0, {encoded.data(),encoded.size()}, {}, table);
    const std::array<std::int16_t,16> literal{0,1,2,3,4,5,6,7,-8,-7,-6,-5,-4,-3,-2,-1};
    require(block.samples == literal && block.count == 16 && block.bytes == 9, "AFC nibble order and signed residuals");
    require(block.history.newest == -1 && block.history.older == -2 && encoded == original, "AFC history and immutable source");
    encoded.fill(0); encoded[0] = 1;
    block = decode_jas_wave_block(0, {encoded.data(),encoded.size()}, {1234,-4321}, table);
    for (auto value : block.samples) require(value == 1234, "one-history predictor");
    encoded[0] = 2;
    block = decode_jas_wave_block(0, {encoded.data(),encoded.size()}, {1234,-4321}, table);
    for (unsigned i = 0; i < 16; ++i) require(block.samples[i] == (i % 2 ? 1234 : -4321), "two-history predictor");
    encoded[0] = 3;
    block = decode_jas_wave_block(0, {encoded.data(),encoded.size()}, {-1,0}, table);
    for (auto value : block.samples) require(value == -1, "negative predictor rounds downward");
    encoded.fill(0x78); encoded[0] = 0xf0;
    block = decode_jas_wave_block(0, {encoded.data(),encoded.size()}, {}, table);
    for (unsigned i = 0; i < 16; ++i) require(block.samples[i] == (i % 2 ? -32768 : 32767), "maximum scale clips before history update");
    for (unsigned bytes = 0; bytes < 9; ++bytes)
        rejects([&]{decode_jas_wave_block(0, {encoded.data(),bytes}, {}, table);});
    for (unsigned bytes = 0; bytes < 64; ++bytes)
        rejects([&]{decode_jas_wave_block(0, {encoded.data(),encoded.size()}, {}, {table.data(),bytes});});
}
}
int main() {
    try { pcm(); afc(); std::puts("native JAS PCM and AFC block decoding passed"); }
    catch (const std::exception& e) { std::fprintf(stderr, "JAS wave decode: %s\n", e.what()); return 1; }
}
