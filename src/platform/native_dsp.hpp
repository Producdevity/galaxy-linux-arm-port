#pragma once
#include <cstddef>
#include <cstdint>

struct JASWaveInfo;
namespace JASDsp { struct TChannel; }

namespace galaxy::platform {
// Coherent host memory replaces the DSP-only SDK cache operations.
void dsp_memory_fence(const void*, std::size_t);
// Borrowed effect history; callers keep it live and serialize updates with JAS.
void register_dsp_effect_buffer(unsigned, std::int16_t*, std::size_t);
void reset_native_dsp_voice(JASDsp::TChannel*);
void configure_native_dsp_wave(JASDsp::TChannel*, const JASWaveInfo&, std::uint32_t aram_offset, std::uint32_t skip);
void configure_native_dsp_oscillator(JASDsp::TChannel*, std::uint32_t type);
// Call only after the audio worker and callbacks have stopped.
void shutdown_native_dsp() noexcept;
struct DspStartupStats { bool booted, tables_ready; std::uint64_t completed_subframes; };
DspStartupStats native_dsp_stats();
}
