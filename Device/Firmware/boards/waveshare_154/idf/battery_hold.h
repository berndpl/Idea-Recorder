// hold.h with direct register access, for the boot loader and for the first moment of the application.
#pragma once
#include "boards/waveshare_154/hold.h"
#include "hal/gpio_ll.h"
#include "hal/rtc_io_ll.h"
#include "soc/gpio_sig_map.h"

static inline void battery_hold_level(int pin, int high) { gpio_ll_set_level(&GPIO, (uint32_t)pin, (uint32_t)high); }
static inline void battery_hold_output(int pin) {
  gpio_ll_set_output_signal_matrix_source(&GPIO, (uint32_t)pin, SIG_GPIO_OUT_IDX, false);
  gpio_ll_output_enable(&GPIO, (uint32_t)pin);
  gpio_ll_func_sel(&GPIO, (uint8_t)pin, PIN_FUNC_GPIO);
}
static inline void battery_hold_hold(int pin) { rtcio_ll_force_hold_enable(pin); }   // GPIO0 to 21 are also RTC pins 0 to 21

static inline void battery_hold_now(void) {
  const struct w154_pin_ops io = {battery_hold_level, battery_hold_output, battery_hold_hold};
  w154_keep_battery_on(&io);
}
