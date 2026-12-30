#include <algorithm>
#include <cstring>

#include "boards/waveshare_154/facts.h"
#include "boards/waveshare_154/idf/parts.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/spi_master.h"
#include "esp_attr.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace w154 {
namespace {
constexpr size_t kChunk = 1000;
DMA_ATTR uint8_t g_chunk[kChunk];             // pictures live in external memory, which this bus does not read directly
spi_device_handle_t g_panel;
i2c_master_bus_handle_t g_i2c;
i2c_master_dev_handle_t g_codec, g_clock;

class EspBus final : public Bus {
 public:
  void level(int pin, bool high) override { gpio_set_level(gpio_num_t(pin), high); }
  void output(int pin) override { gpio_output_enable(gpio_num_t(pin)); }
  void input(int pin) override {
    gpio_set_direction(gpio_num_t(pin), GPIO_MODE_INPUT);
    gpio_set_pull_mode(gpio_num_t(pin), GPIO_FLOATING);
  }
  bool read(int pin) override { return gpio_get_level(gpio_num_t(pin)); }
  void hold(int pin, bool on) override { on ? gpio_hold_en(gpio_num_t(pin)) : gpio_hold_dis(gpio_num_t(pin)); }

  void sleepMs(int ms) override { vTaskDelay(pdMS_TO_TICKS(ms) + 1); }   // the running tick does not count
  int64_t nowMs() override { return esp_timer_get_time() / 1000; }

  void spi(const uint8_t* data, size_t size) override {
    if (!g_panel) return;                     // the panel then never gets busy and is reported as missing
    for (size_t n; size; data += n, size -= n) {
      n = std::min(size, kChunk);
      std::memcpy(g_chunk, data, n);
      spi_transaction_t t = {};
      t.length = n * 8;
      t.tx_buffer = g_chunk;
      n > 32 ? spi_device_transmit(g_panel, &t) : spi_device_polling_transmit(g_panel, &t);
    }
  }
  bool i2cWrite(uint8_t address, const uint8_t* data, size_t size) override {
    const auto d = device(address);
    return d && done(i2c_master_transmit(d, data, size, kI2cLimitMs));
  }
  bool i2cRead(uint8_t address, uint8_t reg, uint8_t* data, size_t size) override {
    const auto d = device(address);
    return d && done(i2c_master_transmit_receive(d, &reg, 1, data, size, kI2cLimitMs));
  }
  bool soundClock(int rate) override { return codecClock(rate); }

 private:
  static i2c_master_dev_handle_t device(uint8_t address) { return address == kCodecAddress ? g_codec : g_clock; }
  static bool done(esp_err_t e) {
    if (e != ESP_OK) i2c_master_bus_reset(g_i2c);   // a part that stopped in the middle holds the data line
    return e == ESP_OK;
  }
};
}  // namespace

Bus& bus() {
  static EspBus b;
  return b;
}

bool beginBuses() {
  spi_bus_config_t spi = {};
  spi.mosi_io_num = pin::kPanelOut;
  spi.sclk_io_num = pin::kPanelClock;
  spi.miso_io_num = spi.quadwp_io_num = spi.quadhd_io_num = -1;
  spi.data4_io_num = spi.data5_io_num = spi.data6_io_num = spi.data7_io_num = -1;
  spi.max_transfer_sz = kChunk;
  spi_device_interface_config_t panel = {};
  panel.clock_speed_hz = kPanelHz;
  panel.mode = 0;
  panel.spics_io_num = -1;                    // select stays low over a whole command, so PanelDriver moves it
  panel.queue_size = 1;
  bool ok = spi_bus_initialize(SPI2_HOST, &spi, SPI_DMA_CH_AUTO) == ESP_OK &&
            spi_bus_add_device(SPI2_HOST, &panel, &g_panel) == ESP_OK;

  i2c_master_bus_config_t i2c = {};
  i2c.i2c_port = I2C_NUM_0;
  i2c.sda_io_num = gpio_num_t(pin::kSda);
  i2c.scl_io_num = gpio_num_t(pin::kScl);
  i2c.clk_source = I2C_CLK_SRC_DEFAULT;
  i2c.glitch_ignore_cnt = 7;                  // the driver's typical value; 4.7k pull-ups are on the board
  if (i2c_new_master_bus(&i2c, &g_i2c) != ESP_OK) return false;
  for (auto [address, handle] : {std::pair{kCodecAddress, &g_codec}, std::pair{kClockAddress, &g_clock}}) {
    i2c_device_config_t d = {};
    d.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    d.device_address = address;
    d.scl_speed_hz = kI2cHz;
    ok = i2c_master_bus_add_device(g_i2c, &d, handle) == ESP_OK && ok;
  }
  return ok;
}

}  // namespace w154
