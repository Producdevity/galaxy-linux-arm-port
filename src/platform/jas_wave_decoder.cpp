#include "platform/jas_wave_decoder.hpp"
#include <algorithm>

namespace galaxy::platform {
namespace {
int signed16(unsigned value) { return value < 32768 ? int(value) : int(value) - 65536; }
std::int16_t saturate(std::int64_t value) {
    return static_cast<std::int16_t>(std::clamp<std::int64_t>(value, -32768, 32767));
}
std::int64_t floor_q11(std::int64_t value) {
    return value / 2048 - (value < 0 && value % 2048 != 0);
}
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
} // namespace galaxy::platform
