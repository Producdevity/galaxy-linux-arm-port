#pragma once
#include "assets/byte_view.hpp"
class JKRHeap;
namespace galaxy::compat {
std::uint32_t native_camera_animation_frames(assets::ByteView);
// The returned native image belongs to heap; the canonical input stays unchanged.
std::uint8_t *load_native_camera_animation(assets::ByteView, JKRHeap *heap);
} // namespace galaxy::compat
