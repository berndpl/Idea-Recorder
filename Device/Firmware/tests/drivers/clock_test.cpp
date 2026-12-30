// The clock chip against its model. Registers from docs/HARDWARE-FACTS.md 11.
#include "boards/waveshare_154/logic/clock_chip.h"
#include "boards/waveshare_154/logic/rails.h"
#include "tests/check.h"
#include "tests/drivers/board_model.h"

using namespace w154;

namespace {
struct Example { int64_t utc; std::array<uint8_t, 7> registers; };   // second to year, from a calendar
const Example kExamples[] = {
    {946684800, {0x00, 0x00, 0x00, 0x01, 6, 0x01, 0x00}},      // 2000-01-01 00:00:00, Saturday
    {951782399, {0x59, 0x59, 0x23, 0x28, 1, 0x02, 0x00}},      // 2000-02-28 23:59:59, Monday
    {951782400, {0x00, 0x00, 0x00, 0x29, 2, 0x02, 0x00}},      // 2000-02-29 00:00:00, Tuesday
    {1893553445, {0x05, 0x04, 0x03, 0x02, 3, 0x01, 0x30}},     // 2030-01-02 03:04:05, Wednesday
    {2147483648, {0x08, 0x14, 0x03, 0x19, 2, 0x01, 0x38}},     // 2038-01-19 03:14:08, Tuesday
    {4102444799, {0x59, 0x59, 0x23, 0x31, 4, 0x12, 0x99}},     // 2099-12-31 23:59:59, Thursday
};
}  // namespace

TEST(S7_03_clock_set_and_read) {
  for (const Example& e : kExamples) {
    model::Board b;
    powerUp(b);
    CHECK(writeClock(b, e.utc));
    for (size_t i = 0; i < 7; i++) CHECK_EQ(int(b.clockRegisters[4 + i]), int(e.registers[i]));
    CHECK_EQ(int(b.clockRegisters[0]), 0);                    // running again
    int64_t utc = 0;
    CHECK_EQ(readClock(b, utc), ClockChip::Set);
    CHECK_EQ(utc, e.utc);
    b.clockRegisters[5] |= 0x80, b.clockRegisters[6] |= 0xC0, b.clockRegisters[7] |= 0xC0, b.clockRegisters[9] |= 0xE0;
    CHECK_EQ(readClock(b, utc), ClockChip::Set);              // unused bits do not count
    CHECK_EQ(utc, e.utc);
    CHECK_EQ(b.faults(), "");
  }
}
TEST(S7_04_clock_that_lost_power_is_unset) {
  model::Board b;
  powerUp(b);
  int64_t utc = 7;
  CHECK_EQ(readClock(b, utc), ClockChip::Unset);
  CHECK(writeClock(b, 1893553445));
  b.clockRegisters[4] |= 0x80;                                // oscillator stopped
  CHECK_EQ(readClock(b, utc), ClockChip::Unset);
  CHECK_EQ(utc, int64_t(7));
}
TEST(S7_04_clock_wrong_answers) {
  struct { int reg; uint8_t value; } wrong[] = {{4, 0x60}, {4, 0x0A}, {5, 0x60}, {6, 0x24}, {7, 0x00}, {7, 0x32},
                                                {9, 0x00}, {9, 0x13}, {10, 0xA0}, {0, 0x20}, {0, 0x02}, {3, 0x00}};
  for (const auto& w : wrong) {
    model::Board b;
    powerUp(b);
    int64_t utc;
    CHECK(writeClock(b, 1893553445));
    b.clockRegisters[size_t(w.reg)] = w.value;
    CHECK_EQ(readClock(b, utc), ClockChip::Unset);
  }
  model::Board b;
  powerUp(b);
  int64_t utc;
  CHECK(writeClock(b, 1893553445));
  b.clockRegisters[9] = 0x02, b.clockRegisters[7] = 0x29;     // 29 February 2030
  CHECK_EQ(readClock(b, utc), ClockChip::Unset);
  b.clockChip = model::Mood::WrongIdentity;                   // all ones, as from a dead bus
  CHECK_EQ(readClock(b, utc), ClockChip::Unset);
  b.clockChip = model::Mood::Silent;
  CHECK_EQ(readClock(b, utc), ClockChip::Silent);
  CHECK(!writeClock(b, 1893553445));
}
TEST(S7_04_clock_write_that_breaks_off_leaves_no_wrong_time) {
  for (int writes = 0; writes < 3; writes++) {
    model::Board b;
    powerUp(b);
    b.clockWritesLeft = writes;
    CHECK(!writeClock(b, 1893553445));
    int64_t utc;
    CHECK_EQ(readClock(b, utc), ClockChip::Unset);
  }
}
TEST(S7_04_clock_refuses_years_it_cannot_hold) {
  model::Board b;
  powerUp(b);
  CHECK(!writeClock(b, 0) && !writeClock(b, 946684799) && !writeClock(b, 4102444800));
}
