#pragma once

#include "graphics/gx_indirect.hpp"

#include <string>

namespace galaxy::gx {

// Visual-fidelity fragment model: TEV in mediump float on normalized values,
// hardware filtering and LOD, and GL blending in place of shader pixel arithmetic.
// GX 8-bit rounding, input wrapping and dithering are not reproduced; comparisons
// and alpha tests quantize to 8 bits. Consumes the transform stage outputs.
// Uniforms: vec4 uGxTevRegisters[4], uGxTevKonst[4] (normalized), ivec2
// uGxTevAlphaRef, vec2 uGxCoordinateScale[16], float uGxSamplerBias[8], and the
// indirect uniforms of the exact model. batched programs read the TEV registers
// from the flat gx_register0..3 inputs of a batched transform instead. Coordinates
// in affine are vec2 inputs used without the projective division.
std::string fast_fragment_source(const TevPipeline&, const IndirectSnapshot&, std::uint8_t maps,
                                 bool early_depth, bool constant_alpha, bool batched = false, std::uint8_t affine = 0);

} // namespace galaxy::gx
