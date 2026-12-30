// The first project code after power-on. The boot loader then checks nearly 3 MB of image, which takes long enough for
// a finger to leave the button, and with it the power (HARDWARE-FACTS 5.1, point 1).
// Hook interface: ESP-IDF, examples/custom_bootloader/bootloader_hooks. Runs before .bss is cleared: only constants.
#include "boards/waveshare_154/idf/battery_hold.h"

void bootloader_hooks_include(void) {}   // makes the linker keep this file

void bootloader_before_init(void) { battery_hold_now(); }
