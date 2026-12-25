#pragma once
#include "assets/byte_view.hpp"
namespace galaxy::platform {
// Decodes from the beginning, because later data refers back to a skipped prefix.
void decode_yaz0_slice(assets::ByteView, void* output, std::size_t capacity, std::uint32_t skip);
}
