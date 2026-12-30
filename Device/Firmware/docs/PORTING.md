# Adding a board

The application knows a board only through `platform/platform.h`. A new board is one new folder; nothing in `core/`,
`services/` or `app/` changes. `boards/stub/` proves it: it has no hardware at all, and the unchanged application runs
on it in the host tests (`tests/device/stub_board_test.cpp`).

## What the board needs

An ESP32-S3 with 8 MB flash and 8 MB PSRAM, a 200 x 200 screen in black and white, two buttons, a microphone, a
speaker, a memory card, Wi-Fi and Bluetooth. If one is missing, return its name from `Power::missing()`; the
application then shows it and stops there.

## Steps

1. **Write down the facts first**: pins, voltages, power-up order and times, each with its source, as in
   `docs/HARDWARE-FACTS.md`. Look first for a pin that keeps the battery connected, and for two outputs on one line.
2. **Copy `boards/stub/`** to `boards/<name>/` and fill in one part after the other. A part that does not answer
   returns false or nothing within the limit stated in `platform.h`. It never stops the start.
3. **Or start from `boards/waveshare_154/`** if the parts are similar:
   - `facts.h`: all pins and times.
   - `logic/`: register sequences and decisions. They see only `bus.h` and are tested on the computer.
   - `idf/`: one small file per part with the ESP-IDF calls.
   - `hold.h` and `bootloader_components/battery_hold/`: keep the battery on from the first moment. Leave both out if
     the board does this itself.
4. **Write a model of the board** like `tests/drivers/board_model.h` from the facts, not from your driver, and test each
   part when it is silent, answers wrongly or is slow.
5. **Name the board to the build**: the two `boards/waveshare_154` lines in `firmware/CMakeLists.txt`,
   the functions of `platform/start.h` in the board folder, the memory settings in
   `sdkconfig.defaults`, and `partitions.csv`.
6. **Build**: `tools/build.sh dev`, then `tools/build.sh release`. Both print their size and stop if it is too large.

## Rules that are easy to miss

- `show()`, `join()`, `scan()` and `read()` may block, but only up to their stated limits.
- An opening microphone never waits for a sound. Capture wins.
- A button that is already down at the start gives one edge with time 0.
- `Store::remove()` returns true only when the bytes are gone, not just the entry.
- Tasks with a stack in external memory cannot write flash. `onInternalStack()` in `idf/tasks.cpp` shows a way.
- A development image must wake within 2 minutes from every sleep, because USB is gone while the chip sleeps, and it
  must use the test names in `logic/identity.h`.
- Do not write eFuses. They cannot be undone, and nothing here needs them.

The emulator of ESP-IDF (`qemu-system-xtensa -machine esp32s3`) starts the image, but stops at the calibration of the
analog converter, which it does not have. It is no substitute for the first start on a board.
