#pragma once

#include <cstdint>

namespace galaxy::platform {

constexpr std::int64_t wii_ticks_per_second = 60750000;

// Ticks since 2000-01-01.
bool unix_time_to_wii_ticks(std::int64_t seconds, std::uint32_t nanoseconds, std::int64_t& result) noexcept;

// Call once before game threads.
void start_native_clock();

}
