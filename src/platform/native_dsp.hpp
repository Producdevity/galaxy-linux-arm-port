#pragma once
#include <cstddef>
#include <cstdint>

namespace galaxy::platform {
// Coherent host memory replaces the DSP-only SDK cache operations.
void dsp_memory_fence(const void*, std::size_t);
// Borrowed effect history; callers keep it live and serialize updates with JAS.
void register_dsp_effect_buffer(unsigned, std::int16_t*, std::size_t);
// Call only after the audio worker and callbacks have stopped.
void shutdown_native_dsp() noexcept;
struct DspStartupStats { bool booted, tables_ready; std::uint64_t completed_subframes; };
DspStartupStats native_dsp_stats();
}
