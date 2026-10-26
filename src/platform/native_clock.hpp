#pragma once

#include <cstdint>

namespace galaxy::platform {

constexpr std::int64_t wii_ticks_per_second = 60750000;

// Convert UTC Unix time to Wii's 2000-01-01 epoch without floating point.
// Returns false for invalid nanoseconds or values outside signed 64-bit ticks.
bool unix_time_to_wii_ticks(std::int64_t seconds, std::uint32_t nanoseconds,
                           std::int64_t& result) noexcept;

// Bootstrap once before game threads. Calibrate UTC wall time once, then advance
// from CLOCK_MONOTONIC so later host clock corrections cannot change frame deltas.
void start_native_clock();

} // namespace galaxy::platform
