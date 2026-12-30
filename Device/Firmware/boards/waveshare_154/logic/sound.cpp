// The register order and values follow HARDWARE-FACTS 9.2, which takes them from
// esp_codec_dev, device/es8311/es8311.c, Copyright Espressif Systems (Shanghai) CO LTD, Apache-2.0.
#include "boards/waveshare_154/logic/sound.h"

#include <algorithm>

#include "boards/waveshare_154/facts.h"

namespace w154 {
namespace {
struct Set { uint8_t reg, value; };

constexpr Set kOpen[] = {
    {0x01, 0x30}, {0x02, 0x00}, {0x03, 0x10}, {0x16, 0x24}, {0x04, 0x10}, {0x05, 0x00},
    {0x0B, 0x00}, {0x0C, 0x00}, {0x10, 0x1F}, {0x11, 0x7F},
    {0x00, 0x80},                                      // run, clocks come from outside
    {0x01, 0x3F},                                      // all clocks on, master clock from its pin
};
constexpr Set kFilter[] = {{0x13, 0x10}, {0x1B, 0x0A}, {0x1C, 0x6A}, {0x44, 0x08}};
constexpr Set kStart[] = {
    {0x00, 0x80}, {0x01, 0x3F}, {0x09, 0x0C}, {0x0A, 0x0C},  // 16 bit, neither direction muted
    {0x17, 0xBF},                                      // microphone 0 dB
    {0x0E, 0x02}, {0x12, 0x00},
    {0x14, 0x1A},                                      // analog microphone, 30 dB
    {0x0D, 0x01}, {0x15, 0x40}, {0x37, 0x08}, {0x45, 0x00},
    {0x16, 0x07},                                      // 42 dB more; check for clipping on a board (9.3)
    {0x32, 0xBF},                                      // playback 0 dB; anything above would clip
    {0x31, 0x00},                                      // not muted
};
constexpr Set kStop[] = {
    {0x32, 0x00}, {0x17, 0x00}, {0x0E, 0xFF}, {0x12, 0x02}, {0x14, 0x00}, {0x0D, 0xFA}, {0x15, 0x00}, {0x02, 0x10},
    {0x00, 0x00}, {0x00, 0x1F}, {0x01, 0x30}, {0x01, 0x00}, {0x45, 0x00}, {0x0D, 0xFC}, {0x02, 0x00},
};
}  // namespace

bool SoundDriver::write(uint8_t reg, uint8_t value) {
  const uint8_t bytes[] = {reg, value};
  return bus_.i2cWrite(kCodecAddress, bytes, sizeof bytes);
}

bool SoundDriver::present() {
  uint8_t id[2] = {};
  write(0x44, 0x08);                     // the first write after power-up may fail (9.2, step 1)
  // One register at a time: a longer read does not move on to the next one (seen on a real board, 2026-12-24).
  return bus_.i2cRead(kCodecAddress, 0xFD, id, 1) && bus_.i2cRead(kCodecAddress, 0xFE, id + 1, 1) && id[0] == 0x83 && id[1] == 0x11;
}

void SoundDriver::amplifier(bool on) {
  bus_.level(pin::kAmplifier, on);
  amplifier_ = on;
}

bool SoundDriver::start(int rate) {
  if (rate_ == rate) return true;
  if (rate_) off();
  // Registers take effect only while the master clock runs (9.1).
  if (!bus_.soundClock(rate)) return false;
  rate_ = rate;
  write(0x44, 0x08);                     // may fail once after power-up
  bool ok = write(0x44, 0x08);
  const auto all = [&](const auto& table) { for (const Set& s : table) ok = ok && write(s.reg, s.value); };
  all(kOpen);
  uint8_t clock = 0;
  ok = ok && bus_.i2cRead(kCodecAddress, 0x06, &clock, 1) && write(0x06, uint8_t(clock & ~0x20));  // bit clock upright
  all(kFilter);
  const Set format[] = {{0x09, 0x0C}, {0x0A, 0x0C}, {0x02, 0x00}, {0x05, 0x00}, {0x03, 0x10},
                        {0x04, uint8_t(rate == 24000 ? 0x10 : 0x20)}, {0x07, 0x00}, {0x08, 0xFF}, {0x06, 0x03}};
  all(format);
  all(kStart);
  if (!ok) {
    bus_.soundClock(0);
    rate_ = 0;
  }
  return ok;
}

bool SoundDriver::openOutput(int rate, int& waitMs) {
  waitMs = 0;
  if ((rate != 16000 && rate != 24000) || (capturing_ && rate != rate_)) return false;
  if (!start(rate)) return false;
  if (!amplifier_) {
    amplifier(true);
    awakeAt_ = bus_.nowMs() + kAmplifierWakeMs;   // the clock sends silence meanwhile; without it the first sound is faint
  }
  waitMs = int(std::max<int64_t>(0, awakeAt_ - bus_.nowMs()));
  return playing_ = true;
}

bool SoundDriver::openInput() {
  if (rate_ != kCaptureRate) playing_ = false;
  if (!start(kCaptureRate)) return false;
  if (!playing_) amplifier(false);
  return capturing_ = true;
}

void SoundDriver::rest() {
  if (!playing_ && amplifier_) amplifier(false);
}

void SoundDriver::off() {
  playing_ = capturing_ = false;
  if (amplifier_) {
    amplifier(false);
    bus_.sleepMs(kAmplifierOffMs);       // amplifier first, codec second, clocks last: no click (9.4)
  }
  if (!rate_) return;
  for (const Set& s : kStop) write(s.reg, s.value);
  bus_.soundClock(0);
  rate_ = 0;
}

}  // namespace w154
