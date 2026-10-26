#pragma once

namespace galaxy::compat {

// A portable f32 approximation within Gekko's documented reciprocal-sqrt bound.
// This does not reproduce hardware estimate bits or PowerPC FPSCR state.
float reciprocal_sqrt(float value);

} // namespace galaxy::compat
