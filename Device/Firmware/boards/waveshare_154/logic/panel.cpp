#include "boards/waveshare_154/logic/panel.h"

#include "boards/waveshare_154/facts.h"

namespace w154 {
namespace {
constexpr size_t kBytes = 5000;                    // 200 rows of 25 bytes, 1 = white (8.3)
constexpr uint8_t kNew = 0x24, kOld = 0x26;        // the two picture banks
constexpr uint8_t kFull = 0xF7, kPartial = 0xFF;   // both end with the panel voltages off (8.4)
}  // namespace

void PanelDriver::command(uint8_t c, const uint8_t* data, size_t size) {
  bus_.level(pin::kPanelData, false);
  bus_.level(pin::kPanelSelect, false);
  bus_.spi(&c, 1);
  if (size) {
    bus_.level(pin::kPanelData, true);
    bus_.spi(data, size);
  }
  bus_.level(pin::kPanelSelect, true);
}

bool PanelDriver::ready(int64_t until) {
  while (bus_.read(pin::kPanelBusy)) {
    if (bus_.nowMs() >= until) return false;
    bus_.sleepMs(2);
  }
  return true;
}

bool PanelDriver::giveUp() {
  state_ = State::Dead;
  known_ = false;
  return false;
}

bool PanelDriver::wake() {
  bus_.level(pin::kPanelReset, false);
  bus_.sleepMs(kPanelResetMs);
  bus_.level(pin::kPanelReset, true);
  bus_.sleepMs(kPanelResetMs);
  if (!ready(bus_.nowMs() + kPanelResetBusyMs)) return false;
  command(0x12);                                   // software reset; keeps the picture memory
  bus_.sleepMs(kPanelResetMs);
  if (!ready(bus_.nowMs() + kPanelResetBusyMs)) return false;
  static constexpr uint8_t lines[] = {0xC7, 0x00, 0x00}, up[] = {0x03}, columns[] = {0x00, 0x18},
                           rows[] = {0x00, 0x00, 0xC7, 0x00}, border[] = {0x05}, sensor[] = {0x80};
  command(0x01, lines, sizeof lines);
  command(0x11, up, sizeof up);
  command(0x44, columns, sizeof columns);
  command(0x45, rows, sizeof rows);
  command(0x3C, border, sizeof border);
  command(0x18, sensor, sizeof sensor);
  state_ = State::Ready;
  return true;
}

bool PanelDriver::begin() {
  if (state_ != State::Asleep) return state_ == State::Ready;
  // A second reset is cheap and helps after a slow supply; then the panel counts as missing.
  return wake() || wake() || giveUp();
}

void PanelDriver::picture(uint8_t bank, const uint8_t* bits) {
  static constexpr uint8_t zero[] = {0x00, 0x00};
  command(0x4E, zero, 1);
  command(0x4F, zero, 2);
  command(bank, bits, kBytes);
}

bool PanelDriver::refresh(uint8_t how, int64_t until) {
  command(0x22, &how, 1);
  command(0x20);
  // A refresh takes at least 300 ms. If BUSY never rises, nothing is connected or the line is broken; going on would
  // write into a running refresh.
  const int64_t rise = bus_.nowMs() + kPanelRiseMs;
  while (!bus_.read(pin::kPanelBusy)) {
    if (bus_.nowMs() >= rise) return false;
    bus_.sleepMs(1);
  }
  return ready(until);
}

bool PanelDriver::show(const uint8_t* bits, bool full) {
  if (state_ == State::Dead) return false;
  const int64_t until = bus_.nowMs() + kPanelLimitMs;
  if (!begin()) return false;
  if (full || !known_) {
    picture(kNew, bits);
    picture(kOld, bits);
    if (!refresh(kFull, until)) return giveUp();
  } else {
    picture(kNew, bits);
    if (!refresh(kPartial, until)) return giveUp();
    // Both banks in line, or an old picture returns with the next refresh (8.4, steps 4 and 5).
    picture(kOld, bits);
    picture(kNew, bits);
  }
  known_ = true;
  return true;
}

void PanelDriver::sleep() {
  if (state_ != State::Ready) return;
  static constexpr uint8_t keepMemory[] = {0x01};
  command(0x10, keepMemory, 1);                    // BUSY stays high from here on: never wait for it (8.2)
  state_ = State::Asleep;
}

}  // namespace w154
