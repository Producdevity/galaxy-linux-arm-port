#pragma once

#include "assets/bytes.hpp"

namespace galaxy::assets {

bool is_yaz0(const Bytes& source);
Bytes decompress_yaz0(const Bytes& source, std::size_t max_output_size);

} // namespace galaxy::assets
