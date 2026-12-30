#include "boards/waveshare_154/facts.h"
#include "boards/waveshare_154/idf/battery_hold.h"
#include "boards/waveshare_154/idf/parts.h"
#include "boards/waveshare_154/logic/battery.h"
#include "boards/waveshare_154/logic/rails.h"
#include "boards/waveshare_154/logic/start.h"
#include "platform/build.h"
#include "driver/usb_serial_jtag.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_attr.h"
#include "esp_flash.h"
#include "esp_private/startup_internal.h"
#include "esp_psram.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"

namespace w154 {
namespace {
// Slow memory of the sleep controller: survives restarts and deep sleep, random after a loss of power.
RTC_NOINIT_ATTR CrashMemory g_crashes;

platform::Wake g_wake;
adc_oneshot_unit_handle_t g_adc;
adc_cali_handle_t g_scale;

// Again here, in case an older boot loader without the hook is on the board. Before memory tests and drivers.
ESP_SYSTEM_INIT_FN(battery_hold, CORE, BIT(0), 1) {
  battery_hold_now();
  return ESP_OK;
}

Reset resetKind() {
  switch (esp_reset_reason()) {
    case ESP_RST_DEEPSLEEP: return Reset::DeepSleep;
    case ESP_RST_PANIC: case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: case ESP_RST_BROWNOUT:
    case ESP_RST_CPU_LOCKUP: case ESP_RST_PWR_GLITCH: return Reset::Crash;
    case ESP_RST_POWERON: case ESP_RST_UNKNOWN: return Reset::PowerOn;
    default: return Reset::Software;              // our own restart, or one asked for over USB
  }
}

[[noreturn]] void deepSleep(int64_t wanted, bool usable) {
  // Only the lower button wakes (REQ-BTN-3). ext1 works with the 10k pull-up while everything else is off (6).
  // A press during the last moments of the shutdown wakes the board at once: it is what the hand wanted.
  if (usable) esp_sleep_enable_ext1_wakeup_io(1ULL << pin::kPower, ESP_EXT1_WAKEUP_ANY_LOW);
  int64_t seconds = sleepSeconds(wanted, platform::developmentBuild());
  if (!seconds && !usable) seconds = 3600;
  if (seconds) esp_sleep_enable_timer_wakeup(uint64_t(seconds) * 1000000);
  esp_deep_sleep_start();
}

class BoardPower final : public platform::Power {
 public:
  platform::Wake wake() override { return g_wake; }
  platform::PowerState read() override {
    platform::PowerState s;
    int mv[16];
    size_t n = 0;
    for (int i = 0; i < 16; i++) if (g_scale && adc_oneshot_get_calibrated_result(g_adc, g_scale, ADC_CHANNEL_3, &mv[n]) == ESP_OK) n++;
    s.millivolts = cellMillivolts(mv, n);
    s.computer = usb_serial_jtag_is_connected();  // start-of-frame packets, one each ms; a charger sends none (15)
    return s;
  }
  [[noreturn]] void sleep(int64_t seconds) override {
    // The console still answers meanwhile. The application waits as well; this holds even if it does not.
    if (const int64_t ms = awakeMs(clock().ms(), platform::developmentBuild())) tasks().sleep(ms);
    const bool usable = waitForRelease(bus());
    bluetooth().stop();
    net().hush();
    wifi().leave();
    endAudio();
    card().close();
    panel().sleep();
    powerDown(bus());
    goodStart(g_crashes);
    onInternalStack([&] { deepSleep(seconds, usable); });
    abort();
  }
  [[noreturn]] void restart() override {
    endAudio();                                   // no click, and no amplifier without a codec
    card().close();
    panel().sleep();                              // waits for a running refresh: the reset cuts the power of the panel
    esp_restart();
  }
  std::string missing() override {
    uint32_t flash = 0;
    esp_flash_get_size(nullptr, &flash);
    // 8 MB each on version V2 of the board, 4 and 2 on V1 (3). Spec 1.3: less is not supported.
    if (!esp_psram_is_initialized() || esp_psram_get_size() < 8 * 1024 * 1024) return "8 MB PSRAM";
    if (flash < 8 * 1024 * 1024) return "8 MB flash";
    return {};
  }
};
}  // namespace

platform::Power& power() {
  static BoardPower p;
  return p;
}

bool beginPower() {
  adc_oneshot_unit_init_cfg_t unit = {};
  unit.unit_id = ADC_UNIT_1;                      // unit 1 works beside Wi-Fi (13)
  adc_oneshot_chan_cfg_t channel = {};
  channel.atten = ADC_ATTEN_DB_12;
  channel.bitwidth = ADC_BITWIDTH_12;
  adc_cali_curve_fitting_config_t scale = {};
  scale.unit_id = ADC_UNIT_1;
  scale.chan = ADC_CHANNEL_3;                     // GPIO4
  scale.atten = ADC_ATTEN_DB_12;
  scale.bitwidth = ADC_BITWIDTH_12;
  if (adc_oneshot_new_unit(&unit, &g_adc) != ESP_OK || adc_oneshot_config_channel(g_adc, ADC_CHANNEL_3, &channel) != ESP_OK ||
      adc_cali_create_scheme_curve_fitting(&scale, &g_scale) != ESP_OK) return false;
  return power().read().millivolts > 0;
}

bool beginStart() {
  const Reset reset = resetKind();
  const bool button = esp_sleep_get_ext1_wakeup_status() & 1ULL << pin::kPower;   // the press may already be over (19.3)
  g_wake = wakeCause(reset, reset == Reset::DeepSleep && button);
  if (minimalStart(g_crashes, reset == Reset::Crash)) return true;
  powerUp(bus());

  esp_timer_create_args_t good = {};
  good.callback = [](void*) { goodStart(g_crashes); };
  good.name = "good start";
  esp_timer_handle_t timer;
  if (esp_timer_create(&good, &timer) == ESP_OK) esp_timer_start_once(timer, kGoodStartMs * 1000);
  return false;
}

// After repeated crashes: no rails, no drivers, no card. USB works without any code, so the board can be flashed.
// The light blinks slowly. After 5 minutes the board sleeps; the lower button then tries a normal start.
void minimalState() {
  log("[Start] minimal state after repeated crashes");
  for (int i = 0; i < 300 || usb_serial_jtag_is_connected(); i++) {
    light().set(i % 2);
    bus().sleepMs(1000);
  }
  bus().input(pin::kLed);
  deepSleep(0, waitForRelease(bus()));
}

}  // namespace w154
