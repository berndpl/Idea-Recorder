// The battery-backed clock (PCF85063A). Holds UTC. HARDWARE-FACTS 11.
#pragma once
#include "boards/waveshare_154/bus.h"

namespace w154 {

enum class ClockChip : uint8_t { Silent, Unset, Set };
// Set only if the oscillator never stopped, the date exists and this firmware wrote it.
ClockChip readClock(Bus& bus, int64_t& utc);
bool writeClock(Bus& bus, int64_t utc);            // 2000 to 2099

}  // namespace w154
