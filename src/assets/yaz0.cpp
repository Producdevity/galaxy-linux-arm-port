#include "assets/yaz0.hpp"

#include <algorithm>
#include <utility>

namespace galaxy::assets {

bool is_yaz0(ByteView source) {
    return source.size() >= 4 && source.be32(0) == 0x59617a30;
}

Bytes decompress_yaz0(ByteView source, std::size_t max_output_size) {
    source.check(0, 16);
    if (!is_yaz0(source)) throw AssetError("invalid Yaz0 magic");
    const std::size_t output_size = source.be32(4);
    if (output_size > max_output_size) throw AssetError("Yaz0 output exceeds limit");
    std::vector<std::uint8_t> output(output_size);
    std::size_t input = 16;
    std::size_t written = 0;
    while (written < output_size) {
        const auto flags = source.u8(input++);
        for (unsigned bit = 0; bit < 8 && written < output_size; ++bit) {
            if ((flags & (0x80u >> bit)) != 0) {
                output[written++] = source.u8(input++);
                continue;
            }
            const auto first = source.u8(input++);
            const auto second = source.u8(input++);
            const std::size_t distance = ((first & 0x0fu) << 8) + second + 1;
            std::size_t count = (first >> 4) + 2;
            if ((first >> 4) == 0) count = source.u8(input++) + 18u;
            if (distance > written) throw AssetError("Yaz0 back-reference before output");
            // JKR's bounded decoder stops at the requested decoded size.
            count = std::min(count, output_size - written);
            for (std::size_t i = 0; i < count; ++i) {
                output[written] = output[written - distance];
                ++written;
            }
        }
    }
    return Bytes(std::move(output));
}

bool is_yaz0(const Bytes& source) { return is_yaz0(ByteView(source)); }
Bytes decompress_yaz0(const Bytes& source, std::size_t limit) { return decompress_yaz0(ByteView(source), limit); }

} // namespace galaxy::assets
