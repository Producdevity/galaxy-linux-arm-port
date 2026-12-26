#pragma once

#include <cstdint>

namespace galaxy::compat {

// Within Gekko's documented error bound, but not equal to its estimate bits.
float reciprocal_sqrt(float value);

// Result bits of fctiwz with invalid-operation exceptions disabled.
std::int32_t truncate_word(float value);

} // namespace galaxy::compat
