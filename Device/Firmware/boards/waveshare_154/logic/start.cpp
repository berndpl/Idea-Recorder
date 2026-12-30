#include "boards/waveshare_154/logic/start.h"

#include <algorithm>

namespace w154 {
namespace {
constexpr uint32_t kMask = 0x5AFE57A7;
void store(CrashMemory& m, uint32_t n) { m = {n, n ^ kMask}; }
}  // namespace

bool minimalStart(CrashMemory& m, bool crashed) {
  uint32_t n = m.check == (m.crashes ^ kMask) ? m.crashes : 0;
  if (crashed) n++;
  if (n < kCrashLimit) {
    store(m, n);
    return false;
  }
  // The next start tries the application once more; one further crash leads straight back here.
  store(m, kCrashLimit - 1);
  return true;
}

void goodStart(CrashMemory& m) { store(m, 0); }

platform::Wake wakeCause(Reset reset, bool button) {
  switch (reset) {
    case Reset::DeepSleep: return button ? platform::Wake::Button : platform::Wake::Timer;
    case Reset::Software: return platform::Wake::Restart;
    case Reset::Crash: return platform::Wake::Crash;
    case Reset::PowerOn: break;
  }
  return platform::Wake::PowerOn;
}

int64_t sleepSeconds(int64_t wanted, bool development) {
  wanted = std::max<int64_t>(wanted, 0);
  if (!development) return wanted;
  return wanted ? std::min(wanted, kDevSleepSeconds) : kDevSleepSeconds;
}
int64_t awakeMs(int64_t nowMs, bool development) { return development ? std::max<int64_t>(kDevAwakeMs - nowMs, 0) : 0; }

}  // namespace w154
