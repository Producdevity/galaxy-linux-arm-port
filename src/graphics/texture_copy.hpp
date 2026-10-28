#pragma once

#include "graphics/efb_clear.hpp"
#include <optional>

namespace galaxy::gx {
struct TextureCopyRegisters {
    std::uint32_t source, size, stride, command;
    bool depth;
};
struct TextureCopy {
    int x = 0, y = 0, width = 0, height = 0;
    unsigned format = 5;
    std::size_t stride = 0;
    bool rgba6 = false, half_scale = false, depth = false, luminance = false;
    int destination_width() const { return half_scale ? width / 2 : width; }
    int destination_height() const { return half_scale ? height / 2 : height; }
    std::optional<EfbClear> clear;
};
TextureCopy plan_texture_copy(const State&, TextureCopyRegisters, bool clear);
std::size_t texture_copy_bytes(const TextureCopy&);
// Input is the copied rectangle's RGBA8 pixels, with bottom-to-top rows.
// Output is canonical GX tiled storage. Tile-row padding is preserved.
void encode_texture_copy(const TextureCopy&, ByteView rgba, std::uint8_t*, std::size_t capacity);
class TextureCopyBackend {
public:
    virtual ~TextureCopyBackend() = default;
    virtual void copy_texture(const TextureCopy&, std::uint8_t*, std::size_t capacity) = 0;
};
} // namespace galaxy::gx
