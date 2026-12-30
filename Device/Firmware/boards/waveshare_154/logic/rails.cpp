#include "boards/waveshare_154/logic/rails.h"

#include <initializer_list>

#include "boards/waveshare_154/facts.h"

namespace w154 {
namespace {
void drive(Bus& bus, int pin, bool high) {
  bus.level(pin, high);     // level before direction, or the pin shows the old level for a moment (5.1, point 6)
  bus.output(pin);
}
}  // namespace

void powerUp(Bus& bus) {
  // No signal may be high while its part has no supply (5.4). GPIO45 and 46 are also start-mode pins.
  for (int p : {pin::kAmplifier, pin::kSoundOut, pin::kSoundMaster, pin::kSoundBit, pin::kSoundWord}) drive(bus, p, false);
  for (int p : {pin::kPanelData, pin::kPanelClock, pin::kPanelOut}) drive(bus, p, false);
  drive(bus, pin::kPanelReset, false);
  drive(bus, pin::kPanelSelect, false);
  bus.input(pin::kPanelBusy);
  drive(bus, pin::kPanelRail, false);
  bus.sleepMs(kPanelRailMs);
  drive(bus, pin::kPanelSelect, true);
  drive(bus, pin::kPanelReset, true);
  drive(bus, pin::kSoundRail, false);
  bus.sleepMs(kSoundRailMs);
}

void powerDown(Bus& bus) {
  drive(bus, pin::kAmplifier, false);
  for (int p : {pin::kSoundMaster, pin::kSoundBit, pin::kSoundWord, pin::kSoundOut}) drive(bus, p, false);
  bus.input(pin::kSda);
  bus.input(pin::kScl);
  drive(bus, pin::kSoundRail, true);
  bus.input(pin::kLed);     // off without current through the pin (14)
  for (int p : {pin::kPanelData, pin::kPanelClock, pin::kPanelOut, pin::kPanelReset, pin::kPanelSelect}) drive(bus, p, false);
  drive(bus, pin::kPanelRail, true);
}

bool wakeButtonReleased(Bus& bus) {
  if (!bus.read(pin::kPower)) return false;
  bus.sleepMs(kReleaseMs);
  return bus.read(pin::kPower);
}
bool waitForRelease(Bus& bus) {
  for (const int64_t until = bus.nowMs() + 30000; bus.nowMs() < until; bus.sleepMs(20))
    if (wakeButtonReleased(bus)) return true;
  return false;
}

}  // namespace w154
