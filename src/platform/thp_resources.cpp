#include "platform/thp_resources.hpp"
#include "compat/native_heap.hpp"
#include <cmath>
#include <cstring>
#include <type_traits>
namespace galaxy::platform {
namespace {
using assets::ByteView;
void require(bool ok, const char *why) {
    if (!ok)
        throw assets::AssetError(why);
}
s16 signed16(ByteView bytes, std::size_t at) {
    const auto word = bytes.be16(at);
    s16 result;
    std::memcpy(&result, &word, 2);
    return result;
}
} // namespace
THPHeader read_thp_header(ByteView bytes, std::uint64_t file_bytes) {
    bytes.check(0, 48);
    THPHeader h{};
    std::memcpy(h.magic, bytes.data(), 4);
    h.version = bytes.be32(4);
    h.bufSize = bytes.be32(8);
    h.audioMaxSamples = bytes.be32(12);
    h.frameRate = bytes.be_float(16);
    h.numFrames = bytes.be32(20);
    h.firstFrameSize = bytes.be32(24);
    h.movieDataSize = bytes.be32(28);
    h.compInfoDataOffsets = bytes.be32(32);
    h.offsetDataOffsets = bytes.be32(36);
    h.movieDataOffsets = bytes.be32(40);
    h.finalFrameDataOffsets = bytes.be32(44);
    const std::uint64_t end = std::uint64_t(h.movieDataOffsets) + h.movieDataSize;
    require(bytes.be32(0) == 0x54485000 && h.version == 0x11000, "unsupported THP header");
    require(h.bufSize >= 16 && h.bufSize <= 4 * 1024 * 1024 && h.firstFrameSize >= 16 &&
                h.firstFrameSize <= h.bufSize && h.numFrames && h.audioMaxSamples <= thp_audio_sample_limit &&
                std::isfinite(h.frameRate) && h.frameRate > 0 && h.frameRate <= 60,
            "invalid THP stream limits");
    require(
        h.compInfoDataOffsets >= 48 && std::uint64_t(h.compInfoDataOffsets) + 20 <= file_bytes &&
            h.movieDataOffsets >= 48 && h.movieDataSize >= h.firstFrameSize && end <= file_bytes &&
            h.finalFrameDataOffsets >= h.movieDataOffsets && h.finalFrameDataOffsets < end &&
            (!h.offsetDataOffsets || std::uint64_t(h.offsetDataOffsets) + std::uint64_t(h.numFrames) * 8 <= file_bytes),
        "THP stream offset exceeds its file");
    return h;
}
THPFrameCompInfo read_thp_components(ByteView bytes) {
    bytes.check(0, 20);
    THPFrameCompInfo c{};
    c.numComponents = bytes.be32(0);
    std::memcpy(c.frameComp, bytes.data() + 4, 16);
    require(c.numComponents == 1 || c.numComponents == 2, "unsupported THP component count");
    require(c.frameComp[0] == 0 && (c.numComponents == 1 || c.frameComp[1] == 1),
            "THP requires video then optional audio");
    return c;
}
THPVideoInfo read_thp_video_info(ByteView bytes) {
    THPVideoInfo info{bytes.be32(0), bytes.be32(4), bytes.be32(8)};
    require(info.xSize && info.ySize && info.xSize <= 1024 && info.ySize <= 1024 && !(info.xSize % 16) &&
                !(info.ySize % 8) && info.videoType <= 2,
            "unsupported THP video dimensions or scan type");
    return info;
}
THPAudioInfo read_thp_audio_info(ByteView bytes) {
    THPAudioInfo info{bytes.be32(0), bytes.be32(4), bytes.be32(8), bytes.be32(12)};
    require((info.sndChannels == 1 || info.sndChannels == 2) && info.sndFrequency && info.sndFrequency <= 48000 &&
                info.sndNumTracks && info.sndNumTracks <= 16,
            "unsupported THP audio metadata");
    return info;
}
std::array<std::uint32_t, 16> read_thp_frame_sizes(ByteView bytes, const THPFrameCompInfo &c, unsigned tracks) {
    require(c.numComponents >= 1 && c.numComponents <= 2 && tracks <= 16, "invalid THP frame component metadata");
    bytes.check(0, 8 + std::size_t(c.numComponents) * 4);
    std::array<std::uint32_t, 16> sizes{};
    std::size_t position = 8 + std::size_t(c.numComponents) * 4;
    for (unsigned i = 0; i < c.numComponents; ++i) {
        sizes[i] = bytes.be32(8 + i * 4);
        require(sizes[i] && sizes[i] <= 4 * 1024 * 1024, "invalid THP component extent");
        const auto copies = c.frameComp[i] == 1 ? tracks : 1u;
        require(copies && c.frameComp[i] <= 1, "invalid THP frame audio tracks");
        const auto length = std::size_t(sizes[i]) * copies;
        bytes.check(position, length);
        position += length;
    }
    return sizes;
}
unsigned decode_thp_audio(ByteView source, std::int16_t *output, std::size_t capacity, unsigned max_samples,
                          bool planar) {
    compat::HostAllocationScope host;
    source.check(0, 80);
    const auto right = source.be32(0), samples = source.be32(4);
    require(max_samples <= thp_audio_sample_limit && samples && samples <= max_samples && output &&
                capacity >= std::size_t(samples) * 2,
            "THP audio sample count exceeds output capacity");
    constexpr std::size_t channel_capacity = ((thp_audio_sample_limit + 13) / 14) * 8;
    struct Packet {
        THPAudioRecordHeader header{};
        std::array<u8, channel_capacity * 2> data;
    } packet;
    static_assert(std::is_standard_layout<Packet>::value && offsetof(Packet, data) == 80);
    const auto encoded = ((std::size_t(samples) + 13) / 14) * 8;
    source.check(80, encoded);
    packet.header.offsetNextChannel = right ? static_cast<u32>(encoded) : 0;
    packet.header.sampleSize = samples;
    for (unsigned i = 0; i < 8; ++i)
        for (unsigned j = 0; j < 2; ++j) {
            packet.header.lCoef[i][j] = signed16(source, 8 + (i * 2 + j) * 2);
            packet.header.rCoef[i][j] = signed16(source, 40 + (i * 2 + j) * 2);
        }
    packet.header.lYn1 = signed16(source, 72);
    packet.header.lYn2 = signed16(source, 74);
    packet.header.rYn1 = signed16(source, 76);
    packet.header.rYn2 = signed16(source, 78);
    std::memcpy(packet.data.data(), source.data() + 80, encoded);
    if (right) {
        require(right >= encoded, "overlapping THP audio channels");
        source.check(80 + std::size_t(right), encoded);
        std::memcpy(packet.data.data() + encoded, source.data() + 80 + right, encoded);
    }
    return THPAudioDecode(output, reinterpret_cast<u8 *>(&packet), planar ? 1 : 0);
}
} // namespace galaxy::platform
