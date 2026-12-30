#include <sys/time.h>

#include <atomic>

#include "boards/waveshare_154/idf/parts.h"
#include "boards/waveshare_154/logic/clock_chip.h"
#include "esp_attr.h"
#include "esp_system.h"
#include "esp_timer.h"

namespace w154 {
namespace {
// The chip's own counter runs on through deep sleep. It is the fallback if the clock chip stops answering.
RTC_DATA_ATTR bool g_setBeforeSleep;
std::atomic<bool> g_known{false};

void setSystem(int64_t utc) {
  const timeval t = {time_t(utc), 0};
  settimeofday(&t, nullptr);
  g_known = g_setBeforeSleep = true;
}

class SystemClock final : public platform::Clock {
 public:
  int64_t ms() override { return esp_timer_get_time() / 1000; }
  bool utc(int64_t& seconds) override {
    if (!g_known) return false;
    seconds = ::time(nullptr);
    return true;
  }
  void setUtc(int64_t seconds) override {
    setSystem(seconds);
    if (!writeClock(bus(), seconds)) log("[Clock] could not be set");
  }
};
}  // namespace

platform::Clock& clock() {
  static SystemClock c;
  return c;
}

bool beginClock() {
  int64_t utc = 0;
  ClockChip state = ClockChip::Silent;
  for (int i = 0; i < 3 && state == ClockChip::Silent; i++) {     // one disturbed transfer must not cost the date
    if (i) bus().sleepMs(10);
    state = readClock(bus(), utc);
  }
  if (state == ClockChip::Set) setSystem(utc);
  else if (state == ClockChip::Silent && esp_reset_reason() == ESP_RST_DEEPSLEEP) g_known = g_setBeforeSleep;
  return state != ClockChip::Silent;
}

}  // namespace w154
