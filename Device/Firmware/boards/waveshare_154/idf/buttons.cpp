#include "boards/waveshare_154/facts.h"
#include "boards/waveshare_154/idf/parts.h"
#include "boards/waveshare_154/logic/edges.h"
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "esp_attr.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hal/gpio_ll.h"

namespace w154 {
namespace {
EdgeQueue g_edges;
std::function<void()> g_wake;
TaskHandle_t g_task;

// Runs from internal memory, so that a flash write cannot delay the time stamp.
void IRAM_ATTR edge(void* lower) {
  const uint32_t pin = lower ? pin::kPower : pin::kBoot;
  g_edges.seen(lower != nullptr, !gpio_ll_get_level(&GPIO, pin), esp_timer_get_time() / 1000);
  BaseType_t woken = pdFALSE;
  if (g_task) vTaskNotifyGiveFromISR(g_task, &woken);
  if (woken) portYIELD_FROM_ISR();
}

class EdgeButtons final : public platform::Buttons {
 public:
  bool poll(platform::ButtonEdge& out) override { return g_edges.poll(out); }
  void onEdge(std::function<void()> wake) override {
    g_wake = std::move(wake);
    tasks().start("buttons", platform::Priority::Audio, 2048, [] {
      g_task = xTaskGetCurrentTaskHandle();
      for (;;) {
        g_wake();                                    // once at the start: an edge may already be waiting
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      }
    });
  }
};

class RecordingLight final : public platform::Light {
 public:
  void set(bool on) override {
    bus().level(pin::kLed, !on);                     // low = on (HARDWARE-FACTS 14)
    bus().output(pin::kLed);
  }
};
}  // namespace

platform::Buttons& buttons() {
  static EdgeButtons b;
  return b;
}
platform::Light& light() {
  static RecordingLight l;
  return l;
}

void beginButtons() {
  rtc_gpio_deinit(gpio_num_t(pin::kPower));          // back from being the wake-up pin (19.3, step 4)
  gpio_install_isr_service(ESP_INTR_FLAG_IRAM);
  for (int p : {pin::kBoot, pin::kPower}) {
    const bool lower = p == pin::kPower;
    bus().input(p);                                  // 10k pull-ups are on the board
    gpio_set_intr_type(gpio_num_t(p), GPIO_INTR_ANYEDGE);
    g_edges.begin(lower, !bus().read(p));
    gpio_isr_handler_add(gpio_num_t(p), edge, reinterpret_cast<void*>(uintptr_t(lower)));
  }
}

}  // namespace w154
