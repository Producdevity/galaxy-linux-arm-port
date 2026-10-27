#pragma once

#include "graphics/gx_tev.hpp"

namespace galaxy::gx {

struct IndirectLookup {
    std::uint8_t map = 0, coordinate = 0, shift_s = 0, shift_t = 0;
};
struct IndirectStage {
    std::uint8_t lookup = 0, matrix = 0, bias = 0; // matrix 0: direct; 1..3: static matrix.
};
struct IndirectMatrix {
    std::array<std::array<std::int32_t, 4>, 2> rows{}; // signed11 coefficients, signed exponent.
};
struct IndirectSnapshot {
    std::array<IndirectLookup, 4> lookups{};
    std::array<IndirectStage, 16> stages{};
    std::array<IndirectMatrix, 3> matrices{};
    std::uint8_t lookup_mask = 0;
    std::uint64_t state_revision = 0;
};
struct IndirectCapture {
    TevStatus status;
    std::shared_ptr<const IndirectSnapshot> snapshot;
    explicit operator bool() const { return static_cast<bool>(status); }
};
// Static matrices, 8-bit offsets, no wrapping, feedback, bump alpha or dynamic matrices.
IndirectCapture capture_indirect(const State&, const TevPipeline&);

// Candidate S17.7 offset arithmetic; GPU agreement is not original-GX precision proof.
std::array<std::int32_t, 2> evaluate_indirect_offset(const IndirectMatrix&, TevColor, std::uint8_t bias);
const char* indirect_offset_glsl();

} // namespace galaxy::gx
