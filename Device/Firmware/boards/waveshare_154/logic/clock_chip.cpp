#include "boards/waveshare_154/logic/clock_chip.h"

#include "boards/waveshare_154/facts.h"

namespace w154 {
namespace {
constexpr uint8_t kStop = 0x20, kTwelveHours = 0x02;
// Register 03 is a free byte, zero after power was lost (PCF85063A data sheet, "Register RAM_byte"). Other firmware
// may have left local time in the chip; without this mark that would become a wrong date on a note.
constexpr uint8_t kOurs = 0x5A;
constexpr int64_t kDay = 86400, kYear2000 = 946684800, kYear2100 = 4102444800;

int fromBcd(uint8_t v) { return (v >> 4) * 10 + (v & 15); }
uint8_t toBcd(int v) { return uint8_t(v / 10 << 4 | v % 10); }
bool isBcd(uint8_t v) { return (v & 15) < 10 && v >> 4 < 10; }
int daysIn(int month, int year) {
  constexpr uint8_t days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  return days[month - 1] + (month == 2 && year % 4 == 0);      // right for 2000 to 2099
}
}  // namespace

ClockChip readClock(Bus& bus, int64_t& utc) {
  uint8_t r[11];
  if (!bus.i2cRead(kClockAddress, 0x00, r, sizeof r)) return ClockChip::Silent;   // in one piece: values belong together
  if (r[0] & (kStop | kTwelveHours) || r[3] != kOurs || r[4] & 0x80) return ClockChip::Unset;
  const uint8_t raw[] = {r[4], uint8_t(r[5] & 0x7F), uint8_t(r[6] & 0x3F), uint8_t(r[7] & 0x3F), uint8_t(r[9] & 0x1F), r[10]};
  for (uint8_t v : raw) if (!isBcd(v)) return ClockChip::Unset;
  const int second = fromBcd(raw[0]), minute = fromBcd(raw[1]), hour = fromBcd(raw[2]), day = fromBcd(raw[3]),
            month = fromBcd(raw[4]), year = fromBcd(raw[5]);
  if (second > 59 || minute > 59 || hour > 23 || month < 1 || month > 12 || day < 1 || day > daysIn(month, year))
    return ClockChip::Unset;
  int64_t days = year * 365 + (year + 3) / 4 + day - 1;
  for (int m = 1; m < month; m++) days += daysIn(m, year);
  utc = kYear2000 + days * kDay + hour * 3600 + minute * 60 + second;
  return ClockChip::Set;
}

bool writeClock(Bus& bus, int64_t utc) {
  if (utc < kYear2000 || utc >= kYear2100) return false;
  const int64_t days = (utc - kYear2000) / kDay;
  const int rest = int((utc - kYear2000) % kDay);
  int year = 0, month = 1, day = int(days);
  for (int n; day >= (n = year % 4 ? 365 : 366); year++) day -= n;
  for (int n; day >= (n = daysIn(month, year)); month++) day -= n;
  const uint8_t stop[] = {0x00, kStop}, run[] = {0x00, 0x00};
  const uint8_t time[] = {0x03, kOurs, toBcd(rest % 60), toBcd(rest / 60 % 60), toBcd(rest / 3600), toBcd(day + 1),
                          uint8_t((days + 6) % 7), toBcd(month), toBcd(year)};   // 1 January 2000 was a Saturday
  return bus.i2cWrite(kClockAddress, stop, 2) && bus.i2cWrite(kClockAddress, time, sizeof time) &&
         bus.i2cWrite(kClockAddress, run, 2);
}

}  // namespace w154
