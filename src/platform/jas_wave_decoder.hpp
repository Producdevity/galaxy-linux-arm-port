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
} // namespace galaxy::platform
