#include "core/power/battery.h"

#include <random>

#include "tests/check.h"

using power::Battery;
using power::Range;

namespace {
constexpr int64_t kT0 = 1800000000;
int millivoltsFor(int percent) {
  for (int mv = 3000; mv < 4300; mv++) if (power::percentOf(mv) >= percent) return mv;
  return 4300;
}
struct Run {                           // one reading per second
  Battery b;
  int64_t ms = 0;
  void hold(int mv, int seconds, bool computer = false) { for (int i = 0; i < seconds; i++, ms += 1000) b.update(mv, computer, ms, 0); }
};
}  // namespace

TEST(battery_percent_never_rises_as_voltage_falls) {
  int before = 100;
  CHECK_EQ(power::percentOf(4200), 100);
  CHECK_EQ(power::percentOf(5000), 100);
  CHECK_EQ(power::percentOf(3300), 0);
  CHECK_EQ(power::percentOf(0), 0);
  for (int mv = 4250; mv > 3200; mv--) {
    const int p = power::percentOf(mv);
    CHECK(p <= before && before - p <= 1);
    before = p;
  }
  CHECK(power::percentOf(power::kSafeRecordingMillivolts) < power::kLowStarts);
}
TEST(AC_PWR_5_low_battery_starts_at_10_and_ends_at_15_percent) {
  Battery b;
  std::mt19937 random(3);
  int64_t now = 0;
  int changes = 0;
  bool was = false;
  const auto at = [&](int percent) {
    for (int i = 0; i < 20; i++, now += 60000) {
      const int noise = i % 7 == 3 ? 60 : int(random() % 5) - 2;    // small noise, and now and then an outlier
      b.update((millivoltsFor(percent) + millivoltsFor(percent + 1)) / 2 + noise, false, now, 0);
      if (b.low() != was) was = b.low(), changes++;
    }
  };
  for (int p = 16; p >= 11; p--) { at(p); CHECK(!b.low()); }
  at(10); CHECK(b.low() && b.mustRest());
  at(9); CHECK(b.low());
  for (int p : {11, 14, 11, 13, 14}) { at(p); CHECK(b.low()); }
  at(15); CHECK(!b.low());
  for (int p : {14, 11, 14, 11}) { at(p); CHECK(!b.low()); }
  CHECK_EQ(changes, 2);
}
TEST(AC_PWR_5_state_survives_sleep_and_a_charger_makes_the_device_usable) {
  Run r;
  r.hold(millivoltsFor(9), 5);
  Battery awake;
  CHECK(awake.unpack(r.b.pack()));
  CHECK(awake.low());
  awake.update(millivoltsFor(12), false, 0, 0);     // wakes at 12 %: still Charge now
  CHECK(awake.mustRest());
  Battery fresh;
  fresh.update(millivoltsFor(12), false, 0, 0);     // without a history, 12 % alone is not low
  CHECK(!fresh.low());
  awake.update(millivoltsFor(9), true, 1000, 0);
  CHECK(awake.low() && !awake.mustRest());
}
TEST(REQ_PWR_7_computer_counts_at_once) {
  Run r;
  r.hold(3700, 1, true);
  CHECK(r.b.charging() && r.b.computer());
  r.hold(3700, 1, false);
  CHECK(!r.b.charging() && !r.b.computer());
}
TEST(REQ_PWR_7_charging_needs_a_rise_of_50_mV_held_for_30_s) {
  for (int rise : {49, 50}) {
    Run r;
    r.hold(3700, 20);
    r.hold(3700 + rise, 30);           // the last reading is 29 s after the first
    CHECK(!r.b.charging());
    r.hold(3700 + rise, 1);
    CHECK_EQ(r.b.charging(), rise == 50);
    r.hold(3700 + rise, 300);
    CHECK_EQ(r.b.charging(), rise == 50);
  }
  // A rise that ends after 29 s does not count, nor does the next one inherit its time.
  Run r;
  r.hold(3700, 20), r.hold(3760, 29), r.hold(3700, 10), r.hold(3760, 29);
  CHECK(!r.b.charging());
  r.hold(3760, 5);
  CHECK(r.b.charging());
  r.hold(3790, 100), r.hold(3730, 10);               // unplugged
  CHECK(r.b.charging());
  r.hold(3730, 30);
  CHECK(!r.b.charging());
}
TEST(REQ_PWR_7_single_outliers_neither_start_nor_stop_charging) {
  Run r;
  r.hold(3700, 20);
  for (int i = 0; i < 40; i++) r.hold(3700, 6), r.hold(3790, 1);
  CHECK(!r.b.charging());
  r.hold(3770, 15), r.hold(3690, 1), r.hold(3770, 20);
  CHECK(r.b.charging());
}
TEST(REQ_PWR_7_charger_connected_during_sleep_is_found_after_waking) {
  Run r;
  r.hold(3700, 20);
  Battery awake;
  CHECK(awake.unpack(r.b.pack()));
  for (int s = 0; s <= 30; s++) { awake.update(3780, false, s * 1000, 0); CHECK_EQ(awake.charging(), s == 30); }
}
TEST(REQ_PWR_9_time_left_needs_six_hours_and_three_readings) {
  const auto after = [](double hours, int readings) {
    Battery b;
    b.update(4150, true, 0, kT0 - 60);               // the charge ends here
    for (int i = 0; i < readings; i++)
      b.update(4000 - 60 * i, false, int64_t(i + 1) * 3600000, kT0 + int64_t(hours * 3600 * i / (readings - 1)));
    return b.timeLeft();
  };
  CHECK(!after(5.9, 3));
  CHECK(after(6.1, 3).has_value());
  CHECK(!after(6.1, 2));
  CHECK(!after(5.99, 10));
  CHECK(after(6.0, 3).has_value());
  // 4000 mV to 3880 mV in 10 hours: the rest lasts in proportion.
  const int from = power::percentOf(4000), to = power::percentOf(3880);
  CHECK_EQ(after(10, 3).value(), int64_t(36000) * to / (from - to));
}
TEST(REQ_PWR_9_no_time_left_while_charging_or_without_any_use) {
  Battery b;
  for (int h = 0; h < 10; h++) b.update(3900, false, h * 3600000, kT0 + h * 3600);
  CHECK(!b.timeLeft());
  b.update(3800, false, 36000000, kT0 + 36000);
  CHECK(b.timeLeft().has_value());
  b.update(3800, true, 36001000, kT0 + 36001);
  CHECK(!b.timeLeft());
}
TEST(battery_history_has_ranges_and_stays_small) {
  Battery b;
  int64_t ms = 0;
  // Sixty days, a reading a minute, charged once in the middle.
  for (int64_t m = 0; m < 60 * 1440; m++, ms += 60000) b.update(m < 30 * 1440 ? 3900 : 3850, m == 30 * 1440, ms, kT0 + m * 60);
  const int64_t now = kT0 + 60 * 86400;
  CHECK(b.pack().size() <= Battery::kMostReadings * 8 + 16);
  const auto day = b.history(Range::Day, now), week = b.history(Range::Week, now), all = b.history(Range::SinceCharge, now);
  CHECK(day.size() >= 100 && day.front().utc >= now - 86400);
  CHECK(week.size() >= day.size() + 6 * 22 && week.front().utc <= now - 7 * 86400 + 3700);
  CHECK(all.front().utc <= kT0 + 30 * 86400 + 700 && !all.front().charging);
  for (size_t i = 1; i < all.size(); i++) CHECK(all[i].utc > all[i - 1].utc && all[i].utc - all[i - 1].utc <= 6 * 3600);
  Battery copy;
  CHECK(copy.unpack(b.pack()));
  CHECK(copy.pack() == b.pack());
  // Without a clock nothing is kept, and a clock set back drops the readings from the future.
  Battery unset;
  unset.update(3900, false, 0, 0);
  CHECK(unset.history(Range::Week, 0).empty());
  b.update(3900, false, ms, kT0 + 1000);
  CHECK(b.history(Range::SinceCharge, now).back().utc == kT0 + 1000 && b.history(Range::SinceCharge, now).size() <= 3);
}
TEST(battery_blob_is_refused_when_damaged) {
  Battery b;
  for (int h = 0; h < 5; h++) b.update(3900 - h, false, h * 3600000, kT0 + h * 3600);
  const std::string good = b.pack();
  Battery other;
  for (size_t i = 0; i < good.size(); i++) {
    std::string bad = good;
    bad[i] = char(bad[i] ^ 0x10);
    CHECK(!other.unpack(bad) && !other.unpack(good.substr(0, i)));
  }
  CHECK(!other.known() && other.history(Range::Week, kT0).empty());
}
TEST(REQ_REC_11_safe_level_is_one_named_value) {
  CHECK_EQ(power::kSafeRecordingMillivolts, 3500);     // a changed value needs a new look at docs/HARDWARE-FACTS.md
  CHECK(!power::safeToRecord(power::kSafeRecordingMillivolts - 1, false));
  CHECK(power::safeToRecord(power::kSafeRecordingMillivolts, false));
  CHECK(power::safeToRecord(3000, true));
}
