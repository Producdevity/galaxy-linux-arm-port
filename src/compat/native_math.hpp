#pragma once

#include <cstdint>

namespace galaxy::compat {

float reciprocal_sqrt(float value);

// As fctiwz with invalid-operation exceptions disabled.
std::int32_t truncate_word(float value);

}
