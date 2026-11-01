#pragma once
#include "assets/byte_view.hpp"
#include <array>

namespace galaxy::platform {
struct AfcHistory { std::int16_t newest = 0, older = 0; };
struct JasWaveBlock {
    std::array<std::int16_t,16> samples{};
    unsigned count = 0, bytes = 0;
    AfcHistory history;
};
// JAS formats: 0=AFC4, 2=PCM8, 3=PCM16. The AFC table is canonical BE16 pairs.
JasWaveBlock decode_jas_wave_block(std::uint8_t format, assets::ByteView source,
                                 AfcHistory history, assets::ByteView afc_table = {});
struct JasWavePlayback {
    std::uint8_t format = 3;
    std::uint32_t samples = 0;
    bool loop = false;
    std::uint32_t loop_start = 0, loop_end = 0;
    // AFC history immediately before the encoded frame containing loop_start.
    AfcHistory loop_history;
};

class JasWaveCursor {
public:
    // Storage stays live; PCM-ring refills must be synchronized with its reader.
    JasWaveCursor(assets::ByteView, JasWavePlayback, assets::ByteView afc_table = {});
    bool read(std::int16_t& sample) {
        // A decoded frame never extends past end_, so a cached sample is never a wrap.
        if (cache_index_ < cache_end_) { sample = cache_[cache_index_++]; ++position_; return true; }
        return read_frame(sample);
    }
    void rewind() noexcept;
    void set_pcm_window(bool loop, std::uint32_t start, std::uint32_t end, std::uint32_t remaining);
    std::uint32_t remaining_samples() const noexcept { return end_ - position_; }
    std::uint32_t position() const noexcept { return position_; }
    std::uint64_t loop_count() const noexcept { return loops_; }
    unsigned decoded_remaining() const noexcept { return cache_end_ - cache_index_; }
    std::size_t encoded_offset() const noexcept { return encoded_offset_; }
    bool finished() const noexcept { return !playback_.loop && position_ == end_; }
private:
    bool read_frame(std::int16_t& sample);
    const std::uint8_t* source_;
    std::size_t source_bytes_;
    assets::ByteView coefficients_;
    JasWavePlayback playback_;
    std::uint32_t position_ = 0, end_;
    std::uint64_t loops_ = 0;
    std::size_t encoded_offset_ = 0;
    AfcHistory history_;
    std::array<std::int16_t,16> cache_{};
    unsigned cache_index_ = 0, cache_end_ = 0;
};
} // namespace galaxy::platform
