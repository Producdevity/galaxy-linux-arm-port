#pragma once
#include "assets/byte_view.hpp"
namespace galaxy::compat {
std::uint32_t native_camera_animation_frames(assets::ByteView);
// Converts in place. The first call marks the magic "ANDN", so later calls do nothing.
std::uint8_t *native_camera_animation(std::uint8_t *file, std::size_t size);
} // namespace galaxy::compat
