// Battery voltage from calibrated readings at the divider (HARDWARE-FACTS 13).
#pragma once
#include <algorithm>
#include <cstddef>

#include "boards/waveshare_154/facts.h"

namespace w154 {

// The middle half of the readings, averaged: single disturbed readings do not count. 0: no battery, or no reading.
// No correction for the 2 % seen on one board (one source): measure first.
inline int cellMillivolts(int* pinMv, size_t count) {
  if (count < 4) return 0;
  std::sort(pinMv, pinMv + count);
  int sum = 0, n = 0;
  for (size_t i = count / 4; i < count - count / 4; i++, n++) sum += pinMv[i];
  const int mv = kDivider * sum / n;
  return mv < kLowestMv || mv > kHighestMv ? 0 : mv;
}

}  // namespace w154
