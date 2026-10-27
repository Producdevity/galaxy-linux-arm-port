#pragma once
#include "assets/byte_view.hpp"
#include <JSystem/JKernel/JKRDisposer.hpp>
#undef gx
#include "graphics/native_gx_sdk.hpp"
#include <memory>
#include <vector>

namespace galaxy::compat {
void load_j3d_array_base(unsigned attribute, const void*);
struct ShapeCommands : JKRDisposer {
    std::vector<std::uint8_t> bytes;
    gx::NativeSource source;
};
std::uint32_t shape_vertex_count(assets::ByteView, std::uint32_t stride);
std::shared_ptr<ShapeCommands> add_shape_texture_matrix(assets::ByteView, std::uint32_t stride,
                                                        std::uint32_t offset, std::uint32_t base);
} // namespace galaxy::compat
