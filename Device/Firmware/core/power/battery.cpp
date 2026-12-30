#include "core/power/battery.h"

#include <algorithm>
#include <cstdint>

namespace power {

namespace {
// The usual shape for a single 4.2 V cell: steep at both ends, flat between 3.7 and 3.9 V. The points are this
// project's own approximation, not a measurement of the reference battery; they should be checked against
// one slow discharge on the board. Between the points the line is straight.
struct Point { int millivolts, percent; };
constexpr Point kCurve[] = {{4200, 100}, {4100, 91}, {4000, 79}, {3900, 64}, {3800, 42}, {3750, 28},
                            {3700, 15},  {3650, 9},  {3600, 6},  {3500, 3},  {3300, 0}};

constexpr int64_t kFreshMs = 5 * 60 * 1000;       // older voltages say nothing about noise
constexpr int64_t kHour = 3600, kDay = 24 * kHour;
constexpr uint8_t kVersion = 1;

void put(std::string& out, uint32_t v, int bytes) { for (int i = 0; i < bytes; i++) out += char(v >> (8 * i)); }
uint32_t get(std::string_view in, size_t at, int bytes) {
  uint32_t v = 0;
  for (int i = 0; i < bytes; i++) v |= uint32_t(uint8_t(in[at + size_t(i)])) << (8 * i);
  return v;
}
uint32_t checksum(std::string_view in) {          // FNV-1a
  uint32_t h = 2166136261u;
  for (char c : in) h = (h ^ uint8_t(c)) * 16777619u;
  return h;
}
constexpr size_t kHead = 12, kOne = 8;
}  // namespace

int percentOf(int mv) {
  if (mv >= kCurve[0].millivolts) return 100;
  for (size_t i = 1; i < std::size(kCurve); i++) {
    const Point &a = kCurve[i - 1], &b = kCurve[i];
    if (mv >= b.millivolts)
      return b.percent + (a.percent - b.percent) * (mv - b.millivolts) / (a.millivolts - b.millivolts);
  }
  return 0;
}

void Battery::update(int mv, bool computer, int64_t now, int64_t utc) {
  mv = std::clamp(mv, 0, 65535);
  if (count_ && now - lastMs_ > kFreshMs) count_ = next_ = 0;
  lastMs_ = now;
  recent_[next_] = mv, next_ = (next_ + 1) % 5, count_ = std::min(count_ + 1, 5);
  // The middle of the last five: a single outlier changes nothing, and a lasting step arrives whole.
  int sorted[5];
  for (int i = 0; i < count_; i++) {
    int at = i;
    for (; at && sorted[at - 1] > recent_[i]; at--) sorted[at] = sorted[at - 1];
    sorted[at] = recent_[i];
  }
  level_ = sorted[count_ / 2];

  if (!rest_) rest_ = level_, restMs_ = now;
  if (computer) {
    computer_ = true, charging_ = false, changeMs_ = -1;
  } else {
    // What the computer had lifted the voltage to is not a charger's rise.
    if (computer_) computer_ = false, rest_ = level_, restMs_ = now;
    // A step is timed from its first reading, not from when the middle value follows.
    const int limit = charging_ ? peak_ - kChargingRise : rest_ + kChargingRise;
    const auto beyond = [&](int v) { return charging_ ? v <= limit : v >= limit; };
    if (!beyond(mv) && !beyond(level_)) changeMs_ = -1;
    else if (changeMs_ < 0) changeMs_ = now;
    if (changeMs_ >= 0 && now - changeMs_ >= kChargingHeldMs && beyond(mv) && beyond(level_)) {
      charging_ = !charging_, changeMs_ = -1;
      rest_ = peak_ = level_, restMs_ = now;
    }
    if (charging_) peak_ = std::max(peak_, level_);
    else if (level_ < rest_) rest_ = level_, restMs_ = now;
    else if (changeMs_ >= 0) restMs_ = now;
    else if (const int64_t minutes = (now - restMs_) / 60000; minutes > 0) {
      // A battery recovers a little after hard work. The level follows slowly, so that this does not add up.
      rest_ = int(std::min<int64_t>(level_, rest_ + minutes)), restMs_ += minutes * 60000;
    }
  }

  if (percent() <= kLowStarts) low_ = true;
  else if (percent() >= kLowEnds) low_ = false;
  if (utc > 0) keep(utc);
}

void Battery::keep(int64_t utc) {
  // If the clock was corrected backwards, readings from the "future" would spoil every graph.
  while (!readings_.empty() && readings_.back().utc > utc) readings_.pop_back();
  const Reading now{utc, uint16_t(level_), uint8_t(percent()), charging()};
  if (!readings_.empty() && utc - readings_.back().utc < 600 && readings_.back().charging == now.charging) return;
  readings_.reserve(kMostReadings + 1);             // once, so that a reading during a recording allocates nothing
  readings_.push_back(now);
  // One reading per hour is plenty after a day, and one in six hours after a week. Changes of charging stay.
  for (size_t i = 1; i + 1 < readings_.size();) {
    const Reading &before = readings_[i - 1], &r = readings_[i], &after = readings_[i + 1];
    const int64_t age = utc - r.utc, gap = age > 7 * kDay ? 6 * kHour : age > kDay ? kHour : 0;
    const bool change = r.charging != before.charging || r.charging != after.charging;
    if (!change && after.utc - before.utc <= gap) readings_.erase(readings_.begin() + int(i));
    else i++;
  }
  if (readings_.size() > kMostReadings) readings_.erase(readings_.begin());
}

size_t Battery::sinceCharge() const {
  size_t i = readings_.size();
  while (i && !readings_[i - 1].charging) i--;
  return i;
}

std::vector<Reading> Battery::history(Range range, int64_t utc) const {
  size_t from = 0;
  if (range == Range::SinceCharge) {
    from = sinceCharge();
    // While it charges, the last run and this charge are shown: a page that is empty then would tell nothing.
    if (from == readings_.size() && charging()) {
      while (from && readings_[from - 1].charging) from--;
      while (from && !readings_[from - 1].charging) from--;
    }
  }
  else while (from < readings_.size() && readings_[from].utc < utc - (range == Range::Day ? kDay : 7 * kDay)) from++;
  return {readings_.begin() + int(from), readings_.end()};
}

std::optional<int64_t> Battery::timeLeft() const {
  if (charging()) return {};
  const size_t from = sinceCharge();
  if (readings_.size() - from < 3) return {};
  const Reading &first = readings_[from], &last = readings_.back();
  const int used = first.percent - last.percent;
  if (last.utc - first.utc < 6 * kHour || used <= 0) return {};
  return (last.utc - first.utc) * last.percent / used;
}

std::string Battery::pack() const {
  std::string out;
  out.reserve(kHead + readings_.size() * kOne + 4);
  out += "BAT", out += char(kVersion);
  put(out, uint32_t(low_) | uint32_t(charging_) << 1 | uint32_t(computer_) << 2, 2);
  put(out, uint32_t(rest_), 2), put(out, uint32_t(peak_), 2), put(out, uint32_t(readings_.size()), 2);
  for (const Reading& r : readings_)
    put(out, uint32_t(r.utc), 4), put(out, r.millivolts, 2), put(out, r.percent, 1), put(out, r.charging, 1);
  put(out, checksum(out), 4);
  return out;
}

bool Battery::unpack(std::string_view in) {
  if (in.size() < kHead + 4 || in.substr(0, 3) != "BAT" || uint8_t(in[3]) != kVersion) return false;
  const size_t n = get(in, 10, 2);
  if (n > kMostReadings || in.size() != kHead + n * kOne + 4 || get(in, in.size() - 4, 4) != checksum(in.substr(0, in.size() - 4)))
    return false;
  std::vector<Reading> readings(n);
  for (size_t i = 0; i < n; i++) {
    const size_t at = kHead + i * kOne;
    readings[i] = {get(in, at, 4), uint16_t(get(in, at + 4, 2)), uint8_t(get(in, at + 6, 1)), get(in, at + 7, 1) == 1};
    if (readings[i].percent > 100 || (i && readings[i].utc < readings[i - 1].utc)) return false;
  }
  const uint32_t flags = get(in, 4, 2);
  *this = Battery();
  low_ = flags & 1, charging_ = flags & 2, computer_ = flags & 4;
  rest_ = int(get(in, 6, 2)), peak_ = int(get(in, 8, 2));
  readings_ = std::move(readings);
  return true;
}

}  // namespace power
