#pragma once
#include "assets/byte_view.hpp"
namespace galaxy::compat {
// Frames of an animation in either byte order.
std::uint32_t native_camera_animation_frames(assets::ByteView);
// Converts a camera animation to native byte order in place, as the game reads it in place. The
// first call marks its magic "ANDN", so later calls do nothing. Returns file.
std::uint8_t *native_camera_animation(std::uint8_t *file, std::size_t size);
} // namespace galaxy::compat
