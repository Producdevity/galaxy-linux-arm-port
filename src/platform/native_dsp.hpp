#pragma once
#include <cstddef>
#include <cstdint>

namespace galaxy::platform {
// Replaces the SDK's cache operations; host memory is coherent.
void dsp_memory_fence(const void*, std::size_t);
// The DMA address the audio DSP uses for game memory; 0 for nullptr. Aborts for memory outside the
// game arenas and the JAudio tables.
std::uint32_t dsp_address(const void*);
inline std::uint32_t dsp_address(std::uintptr_t pointer) { return dsp_address(reinterpret_cast<const void*>(pointer)); }
// Call only after the audio worker and callbacks have stopped.
void shutdown_native_dsp() noexcept;
}
