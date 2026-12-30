#include <atomic>

#include "boards/waveshare_154/facts.h"
#include "boards/waveshare_154/idf/parts.h"
#include "boards/waveshare_154/logic/sound.h"
#include "driver/i2s_std.h"
#include "esp_attr.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

namespace w154 {
namespace {
// Capture: 8 buffers of 32 ms. The reading task may be late by about 220 ms before a sample is lost; the long buffer
// against a slow card belongs to the recorder service, in external memory.
constexpr uint32_t kInBuffers = 8, kInFrames = 512;
constexpr uint32_t kOutBuffers = 4, kOutFrames = 240;      // 40 ms at 24 kHz, 60 ms at 16 kHz
constexpr int64_t kLingerUs = 5000000;                     // quiet time before the amplifier goes off

i2s_chan_handle_t g_out, g_in;
bool g_outRuns, g_inRuns;
std::atomic<uint32_t> g_lost{0};
std::atomic<bool> g_playing{false};
SemaphoreHandle_t g_lock;
esp_timer_handle_t g_quiet;

class Locked {
 public:
  explicit Locked(TickType_t wait = portMAX_DELAY) : got_(xSemaphoreTake(g_lock, wait) == pdTRUE) {}
  ~Locked() { if (got_) xSemaphoreGive(g_lock); }
  Locked(const Locked&) = delete;
  Locked& operator=(const Locked&) = delete;
  explicit operator bool() const { return got_; }
 private:
  const bool got_;
};

bool IRAM_ATTR overflowed(i2s_chan_handle_t, i2s_event_data_t* e, void*) {
  g_lost.fetch_add(e->size / sizeof(int16_t), std::memory_order_relaxed);
  return false;
}
i2s_std_clk_config_t clockFor(int rate) {
  i2s_std_clk_config_t c = I2S_STD_CLK_DEFAULT_CONFIG(uint32_t(rate));
  static_assert(kMasterPerSample == 256);
  c.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  return c;
}
bool createChannels() {
  i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  channel.dma_desc_num = kOutBuffers;
  channel.dma_frame_num = kOutFrames;
  channel.auto_clear = true;                               // silence, not the last buffer again
  if (i2s_new_channel(&channel, &g_out, nullptr) != ESP_OK) return false;
  channel.dma_desc_num = kInBuffers;
  channel.dma_frame_num = kInFrames;
  if (i2s_new_channel(&channel, nullptr, &g_in) != ESP_OK) return false;
  i2s_std_config_t c = {};
  c.clk_cfg = clockFor(kCaptureRate);
  c.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO);
  c.gpio_cfg = {gpio_num_t(pin::kSoundMaster), gpio_num_t(pin::kSoundBit), gpio_num_t(pin::kSoundWord),
                gpio_num_t(pin::kSoundOut), gpio_num_t(pin::kSoundIn), {}};
  c.slot_cfg.slot_mask = I2S_STD_SLOT_BOTH;
  if (i2s_channel_init_std_mode(g_out, &c) != ESP_OK) return false;
  c.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;                // the one microphone (HARDWARE-FACTS 9.1)
  if (i2s_channel_init_std_mode(g_in, &c) != ESP_OK) return false;
  i2s_event_callbacks_t events = {};
  events.on_recv_q_ovf = overflowed;
  return i2s_channel_register_event_callback(g_in, &events, nullptr) == ESP_OK;
}
void stopCapture() {
  if (g_inRuns) i2s_channel_disable(g_in);
  g_inRuns = false;
}

SoundDriver& driver() {
  static SoundDriver d(bus());
  return d;
}

class CodecAudio final : public platform::Audio {
 public:
  bool openOutput(int rate) override {
    esp_timer_stop(g_quiet);
    int waitMs = 0;
    {
      Locked l;
      if (!driver().openOutput(rate, waitMs)) return false;
    }
    if (waitMs) bus().sleepMs(waitMs);                     // without the lock: a capture must not wait for this
    Locked l;
    return g_playing = driver().playing();                 // false if a capture came in between
  }
  size_t write(const int16_t* samples, size_t count) override {
    // Without the lock: a capture must be able to end this sound at once.
    size_t bytes = 0;
    if (g_playing) i2s_channel_write(g_out, samples, count * sizeof *samples, &bytes, 1000);
    return bytes / sizeof *samples;
  }
  void drain() override {
    static constexpr int16_t silence[kOutFrames] = {};
    // Once this much silence was accepted, everything before it has left the buffers.
    for (uint32_t i = 0; i <= kOutBuffers; i++) if (write(silence, kOutFrames) != kOutFrames) return;
  }
  void closeOutput() override {
    Locked l;
    g_playing = false;
    driver().closeOutput();
    esp_timer_stop(g_quiet);
    esp_timer_start_once(g_quiet, kLingerUs);
  }
  bool openInput() override {
    Locked l;
    stopCapture();
    const bool ok = driver().openInput();
    g_playing = driver().playing();
    g_lost = 0;
    if (ok) g_inRuns = i2s_channel_enable(g_in) == ESP_OK;
    if (ok && !g_inRuns) driver().closeInput();
    return g_inRuns;
  }
  size_t read(int16_t* samples, size_t count) override {
    size_t bytes = 0;
    i2s_channel_read(g_in, samples, count * sizeof *samples, &bytes, 100);
    return bytes / sizeof *samples;
  }
  uint32_t lost() override { return g_lost; }
  void closeInput() override {
    Locked l;
    stopCapture();
    driver().closeInput();
  }
};
}  // namespace

platform::Audio& audio() {
  static CodecAudio a;
  return a;
}

// The channels stay for good and only stop: a task may be inside write() at any time.
bool codecClock(int rate) {
  stopCapture();
  if (g_outRuns) i2s_channel_disable(g_out);
  g_outRuns = false;
  if (!rate) return true;
  if (!g_out || !g_in) return false;
  const i2s_std_clk_config_t c = clockFor(rate);
  if (i2s_channel_reconfig_std_clock(g_out, &c) != ESP_OK || i2s_channel_reconfig_std_clock(g_in, &c) != ESP_OK) return false;
  return g_outRuns = i2s_channel_enable(g_out) == ESP_OK;
}

bool beginAudio() {
  g_lock = xSemaphoreCreateMutex();
  esp_timer_create_args_t quiet = {};
  // Only a pin change and no wait, so it may run in the timer task.
  quiet.callback = [](void*) {
    if (Locked l(0); l) driver().rest();   // busy means that a sound is starting
  };
  quiet.name = "quiet";
  const bool ready = esp_timer_create(&quiet, &g_quiet) == ESP_OK && createChannels();
  return driver().present() && ready;
}

void endAudio() {
  esp_timer_stop(g_quiet);
  Locked l;
  g_playing = false;
  driver().off();
}

}  // namespace w154
