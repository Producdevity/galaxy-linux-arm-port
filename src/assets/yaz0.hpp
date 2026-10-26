#pragma once

#include "assets/byte_view.hpp"

namespace galaxy::assets {

bool is_yaz0(const Bytes& source);
bool is_yaz0(ByteView source);
Bytes decompress_yaz0(const Bytes& source, std::size_t max_output_size);
Bytes decompress_yaz0(ByteView source, std::size_t max_output_size);

} // namespace galaxy::assets
