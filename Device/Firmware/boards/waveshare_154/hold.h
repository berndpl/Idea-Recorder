/* Keeps the battery connected. C, because the boot loader runs it before anything else.
 *
 * On battery the board lives only while the lower button is pressed, until GPIO17 is high (HARDWARE-FACTS 5.1).
 * The order matters: level first, then output, then hold. The other way round gives a low pulse, and a low pulse
 * switches the board off (5.1, points 4 and 6). After deep sleep and after a crash the pin is still held; the hold is
 * never released, so writing level and output again changes nothing on the pin (17.3). */
#pragma once

#define W154_BATTERY_HOLD_PIN 17

struct w154_pin_ops {
  void (*level)(int pin, int high);
  void (*output)(int pin);
  void (*hold)(int pin);
};

static inline void w154_keep_battery_on(const struct w154_pin_ops* io) {
  io->level(W154_BATTERY_HOLD_PIN, 1);
  io->output(W154_BATTERY_HOLD_PIN);
  io->hold(W154_BATTERY_HOLD_PIN);
}
