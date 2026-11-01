#include "platform/jas_wave_decoder.hpp"
#include <algorithm>

namespace galaxy::platform {
namespace {
int signed16(unsigned value) { return value < 32768 ? int(value) : int(value) - 65536; }
std::int16_t saturate(std::int64_t value) {
    return static_cast<std::int16_t>(std::clamp<std::int64_t>(value, -32768, 32767));
}
// Floor division by 2048.
std::int64_t floor_q11(std::int64_t value) { return value >> 11; }
}
JasWaveBlock decode_jas_wave_block(std::uint8_t format, assets::ByteView source,
                                 AfcHistory history, assets::ByteView afc_table) {
    JasWaveBlock result;
    result.history = history;
    switch (format) {
    case 2: {
        const int value = source.u8(0);
        result.samples[0] = static_cast<std::int16_t>((value < 128 ? value : value - 256) * 256);
        result.count = result.bytes = 1;
        return result;
    }
    case 3:
        result.samples[0] = static_cast<std::int16_t>(signed16(source.be16(0)));
        result.count = 1;
        result.bytes = 2;
        return result;
    case 0: {
        source.check(0, 9);
        afc_table.check(0, 64);
        const unsigned header = source.u8(0), predictor = header & 15;
        const auto first = signed16(afc_table.be16(predictor * 4));
        const auto second = signed16(afc_table.be16(predictor * 4 + 2));
        const std::int64_t scale = std::int64_t(1) << (header >> 4);
        for (unsigned i = 0; i < 16; ++i) {
            const unsigned packed = source.u8(1 + i / 2);
            const int nibble = (packed >> (i % 2 ? 0 : 4)) & 15;
            const int residual = nibble < 8 ? nibble : nibble - 16;
            const auto prediction = floor_q11(std::int64_t(first) * result.history.newest +
                                              std::int64_t(second) * result.history.older);
            const auto sample = saturate(prediction + residual * scale);
            result.samples[i] = sample;
            result.history.older = result.history.newest;
            result.history.newest = sample;
        }
        result.count = 16;
        result.bytes = 9;
        return result;
    }
    default:
        throw assets::AssetError("unsupported native JAS sample format");
    }
}
JasWaveCursor::JasWaveCursor(assets::ByteView source, JasWavePlayback playback,
                             assets::ByteView coefficients)
    : source_(source.data()), source_bytes_(source.size()), coefficients_(coefficients), playback_(playback),
      end_(playback.loop ? playback.loop_end : playback.samples) {
    if (playback.format != 0 && playback.format != 2 && playback.format != 3)
        throw assets::AssetError("unsupported native JAS playback format");
    if (playback.loop && (playback.loop_start >= end_ || end_ > playback.samples))
        throw assets::AssetError("invalid native JAS playback loop");
    const std::uint64_t bytes = playback.format == 0 ? ((std::uint64_t(end_) + 15) / 16) * 9 :
                                std::uint64_t(end_) * (playback.format == 3 ? 2 : 1);
    if (bytes > source.size()) throw assets::AssetError("native JAS playback exceeds sample data");
    if (playback.format == 0 && end_) coefficients.check(0, 64);
}
void JasWaveCursor::rewind() noexcept {
    position_ = 0;
    loops_ = 0;
    encoded_offset_ = 0;
    history_ = {};
    cache_index_ = cache_end_ = 0;
}
void JasWaveCursor::set_pcm_window(bool loop, std::uint32_t start, std::uint32_t end, std::uint32_t remaining) {
    if (playback_.format != 2 && playback_.format != 3)
        throw assets::AssetError("dynamic playback windows require PCM");
    const auto capacity = source_bytes_ / (playback_.format == 3 ? 2 : 1);
    const std::uint64_t current_end = std::uint64_t(position_) + remaining;
    if (current_end > capacity || current_end > UINT32_MAX || start > capacity || end > capacity || (loop && start >= end))
        throw assets::AssetError("PCM playback window exceeds source capacity");
    playback_.loop = loop;
    playback_.loop_start = start;
    playback_.loop_end = end;
    end_ = current_end;
    cache_index_ = cache_end_ = 0;
}
bool JasWaveCursor::read_frame(std::int16_t& sample) {
    if (position_ == end_) {
        if (!playback_.loop) return false;
        position_ = playback_.loop_start;
        end_ = playback_.loop_end;
        history_ = playback_.loop_history;
        cache_index_ = cache_end_ = 0;
        ++loops_;
    }
    if (cache_index_ == cache_end_ && playback_.format != 0) {
        // PCM frames are single samples inside the extent validated on construction and
        // by set_pcm_window; read them without the general block decoder.
        const auto* at = source_ + std::size_t(position_) * (playback_.format == 3 ? 2 : 1);
        sample = playback_.format == 3 ? static_cast<std::int16_t>((at[0] << 8) | at[1])
                                       : static_cast<std::int16_t>(static_cast<std::int8_t>(at[0]) * 256);
        encoded_offset_ = std::size_t(at - source_) + (playback_.format == 3 ? 2 : 1);
        ++position_;
        return true;
    }
    if (cache_index_ == cache_end_) {
        const unsigned frame_samples = playback_.format == 0 ? 16 : 1;
        const unsigned frame_bytes = playback_.format == 0 ? 9 : playback_.format == 3 ? 2 : 1;
        const auto frame = position_ / frame_samples;
        const auto block = decode_jas_wave_block(playback_.format,
            assets::ByteView(source_ + std::size_t(frame) * frame_bytes, frame_bytes), history_, coefficients_);
        encoded_offset_ = std::size_t(frame) * frame_bytes + frame_bytes;
        cache_ = block.samples;
        history_ = block.history;
        cache_index_ = position_ % frame_samples;
        cache_end_ = std::min<std::uint32_t>(frame_samples, end_ - frame * frame_samples);
    }
    sample = cache_[cache_index_++];
    ++position_;
    return true;
}
} // namespace galaxy::platform
