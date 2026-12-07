#pragma once

#include <cstdint>
#include <string>

namespace avm::pal {

// Milliseconds on a monotonic clock; safe for timeouts and frame age math.
std::int64_t monotonic_ms();

void sleep_ms(std::int64_t milliseconds);

// Wall-clock time formatted as "YYYY-MM-DD HH:MM:SS.mmm".
std::string wall_time_string();

} // namespace avm::pal
