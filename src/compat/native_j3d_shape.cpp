#include "compat/native_j3d_shape.hpp"
#include "compat/native_heap.hpp"
#include "graphics/native_gx_writer.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace galaxy::compat {
void load_j3d_array_base(unsigned attribute, const void* data) {
    if (!galaxy_gx_sdk_guard()) return;
    const unsigned array = attribute==GX_VA_NBT ? 1 : attribute-GX_VA_POS;
    if (array>15) throw std::invalid_argument("invalid J3D array attribute");
    // Zero plus an index could alias a live token; the high sentinel cannot.
    const auto token = data ? galaxy_gx_array_address(array,data) : UINT32_MAX;
    galaxy_gx_write_u8(8); galaxy_gx_write_u8(0xa0+array); galaxy_gx_write_u32(token);
}
namespace {
constexpr std::size_t byte_limit = 32 * 1024 * 1024;
struct ShapeLayout {
    std::size_t end = 0;
    std::uint32_t vertices = 0;
};
ShapeLayout inspect(assets::ByteView input, std::uint32_t stride) {
    if (!stride || input.size() > byte_limit)
        throw assets::AssetError("invalid shape command stride/size");
    ShapeLayout result;
    for (std::size_t at = 0; at < input.size();) {
        auto command = input.u8(at++);
        if (!command)
            continue;
        switch (command & 0xf8) {
        case 0x80:
        case 0x90:
        case 0x98:
        case 0xa0:
        case 0xa8:
        case 0xb0:
        case 0xb8:
            break;
        default:
            throw assets::AssetError("unsupported command in shape vertex data");
        }
        auto count = input.be16(at);
        at += 2;
        if (count > (input.size() - at) / stride)
            throw assets::AssetError("shape vertex payload outside command list");
        at += std::size_t(count) * stride;
        result.end = at;
        result.vertices += count;
    }
    return result;
}
} // namespace
std::uint32_t shape_vertex_count(assets::ByteView input, std::uint32_t stride) {
    return inspect(input, stride).vertices;
}
std::shared_ptr<ShapeCommands> add_shape_texture_matrix(assets::ByteView input, std::uint32_t stride,
                                                        std::uint32_t offset, std::uint32_t base) {
    const auto layout = inspect(input, stride);
    if (offset > stride || layout.end + layout.vertices > byte_limit - 31)
        throw assets::AssetError("invalid expanded shape command size/offset");
    auto result = std::make_shared<ShapeCommands>();
    HostAllocationScope payload;
    result->bytes.resize(std::max(std::size_t{32}, (layout.end + layout.vertices + 31) & ~std::size_t{31}));
    auto *out = result->bytes.data();
    for (std::size_t at = 0; at < layout.end;) {
        const auto command = input.u8(at);
        if (!command) {
            *out++ = 0;
            ++at;
            continue;
        }
        const auto count = input.be16(at + 1);
        std::memcpy(out, input.data() + at, 3);
        out += 3;
        at += 3;
        for (unsigned v = 0; v < count; ++v) {
            const auto *vertex = input.data() + at;
            std::memcpy(out, vertex, offset);
            out += offset;
            *out++ = static_cast<std::uint8_t>(base + *vertex);
            std::memcpy(out, vertex + offset, stride - offset);
            out += stride - offset;
            at += stride;
        }
    }
    result->source = gx::register_bound_source(result->bytes.data(), result->bytes.size(),
                                               gx::SourceEncoding::canonical_big_endian);
    if (!result->source)
        throw assets::AssetError("expanded shape command GPU registration failed");
    return result;
}
} // namespace galaxy::compat
