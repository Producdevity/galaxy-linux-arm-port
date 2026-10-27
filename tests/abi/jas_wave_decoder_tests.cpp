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
void playback() {
    static_assert(sizeof(JasWaveCursor) <= 160);
    const std::uint8_t pcm[]{2,9,252};
    JasWaveCursor loop({pcm,3}, {2,10,true,1,3,{}});
    for (unsigned i = 0; i < 80; ++i) {
        std::int16_t sample = 777;
        require(loop.read(sample), "PCM loop remains active");
        const int expected = i == 0 ? 512 : i % 2 ? 2304 : -1024;
        require(sample == expected && !loop.finished(), "PCM loop boundaries ignore unreachable nominal tail");
    }
    require(loop.loop_count() == 39, "PCM loop count tracks actual wraps");
    loop.rewind();
    require(loop.position() == 0 && loop.loop_count() == 0, "rewind clears playback progress");
    const ByteView table(JASDsp::DSPADPCM_FILTER,sizeof(JASDsp::DSPADPCM_FILTER));
    std::array<std::uint8_t,18> encoded;
    encoded.fill(0x11); encoded[0] = encoded[9] = 1;
    JasWaveCursor afc_loop({encoded.data(),encoded.size()}, {0,100,true,5,21,{}}, table);
    for (unsigned i = 0; i < 80; ++i) {
        std::int16_t sample = 777;
        require(afc_loop.read(sample), "AFC loop remains active");
        const int expected = i < 21 ? i + 1 : 6 + (i - 21) % 16;
        require(sample == expected, "AFC nonaligned loop restores frame history and skips prefix");
    }
    require(afc_loop.loop_count() == 4, "AFC loop count tracks wraps inside cache frames");
    JasWaveCursor later_loop({encoded.data(),encoded.size()}, {0,100,true,17,29,{16,15}}, table);
    for (unsigned i = 0; i < 80; ++i) {
        std::int16_t value = 777;
        const int expected = i < 29 ? i + 1 : 18 + (i - 29) % 12;
        require(later_loop.read(value) && value == expected, "AFC loop restores nonzero frame histories");
    }
    afc_loop.rewind(); std::int16_t sample = 777;
    require(afc_loop.read(sample) && sample == 1, "AFC rewind clears decoder history/cache");
    JasWaveCursor finite({encoded.data(),encoded.size()}, {0,21}, table);
    for (int expected = 1; expected <= 21; ++expected)
        require(finite.read(sample) && sample == expected, "finite AFC sample sequence");
    require(finite.finished() && finite.position() == 21, "finite AFC completion excludes encoded tail samples");
    sample = 777;
    require(!finite.read(sample) && sample == 777, "finished voice does not fabricate output");
    std::array<std::uint8_t,8> ring{1,2,3,4,5,6,7,8};
    JasWaveCursor stream({ring.data(),ring.size()}, {2,8,true,0,8,{}});
    for (int expected=1;expected<=3;++expected) require(stream.read(sample)&&sample==expected*256,"PCM ring initial prefix");
    stream.set_pcm_window(true,5,8,1);
    for(int expected:{4,6,7,8,6})require(stream.read(sample)&&sample==expected*256,"current end may precede next loop start");
    require(stream.position()==6&&stream.remaining_samples()==2,"PCM window separates current remaining and future loop bounds");
    auto before=stream;
    rejects([&]{stream.set_pcm_window(true,0,8,UINT32_MAX);});
    require(stream.position()==before.position()&&stream.loop_count()==before.loop_count(),"invalid window update is transactional");
    stream.set_pcm_window(false,0,8,1);
    require(stream.read(sample)&&sample==7*256&&stream.finished(),"PCM window can disable looping at a shortened current end");
    sample=777;require(!stream.read(sample)&&sample==777,"shortened window leaves exhausted output untouched");
    JasWaveCursor grow({ring.data(),ring.size()}, {2,8,true,0,4,{}});
    for(int expected=1;expected<=3;++expected)require(grow.read(sample)&&sample==expected*256,"PCM growth prefix");
    grow.set_pcm_window(true,0,8,5);ring[0]=9;
    for(int expected:{4,5,6,7,8,9})require(grow.read(sample)&&sample==expected*256,"PCM window grows within allocation and observes synchronized retired-slot refill");
    rejects([&]{finite.set_pcm_window(true,0,21,1);});
    sample=777;JasWaveCursor empty({}, {3,0});
    require(empty.finished() && !empty.read(sample) && sample == 777, "empty PCM voice completes without a read");
    for (unsigned bytes = 0; bytes < 18; ++bytes)
        rejects([&]{JasWaveCursor invalid({encoded.data(),bytes}, {0,21}, table);});
    rejects([&]{JasWaveCursor invalid({pcm,3}, {3,2});});
    rejects([&]{JasWaveCursor invalid({pcm,3}, {1,1});});
    rejects([&]{JasWaveCursor invalid({pcm,3}, {2,3,true,3,3,{}});});
    rejects([&]{JasWaveCursor invalid({pcm,3}, {2,3,true,0,4,{}});});
    rejects([&]{JasWaveCursor invalid({pcm,3}, {3,UINT32_MAX});});
}
}
int main() {
    try { pcm(); afc(); playback(); std::puts("native JAS PCM and AFC block decoding passed"); }
    catch (const std::exception& e) { std::fprintf(stderr, "JAS wave decode: %s\n", e.what()); return 1; }
}
