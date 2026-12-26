#pragma once

#include <cstdint>

namespace galaxy::platform {

constexpr std::int64_t wii_ticks_per_second = 60750000;

// To the Wii's 2000-01-01 epoch.
bool unix_time_to_wii_ticks(std::int64_t seconds, std::uint32_t nanoseconds,
                           std::int64_t& result) noexcept;

// Call once before game threads. Reads UTC once, then advances from CLOCK_MONOTONIC so later clock
// corrections cannot change frame deltas.
void start_native_clock();

} // namespace galaxy::platform
