// Calendar arithmetic and the user's time zone, without the C library's time zone code:
// its zone is process-wide, not safe across tasks, and needs a database the device does not carry.
// Day arithmetic: Howard Hinnant, "chrono-Compatible Low-Level Date Algorithms",
// https://howardhinnant.github.io/date_algorithms.html
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace timing {

struct Civil {
  int year = 1970, month = 1, day = 1, hour = 0, minute = 0, second = 0;
  int weekday = 4;              // 0 is Sunday
  bool operator==(const Civil&) const = default;
};
int64_t daysFromCivil(int year, int month, int day);   // days since 1970-01-01
int daysInMonth(int year, int month);
Civil civil(int64_t seconds);
int64_t seconds(const Civil& c);                       // ignores weekday

// The one spelling of a time used on both links (X-ID): YYYY-MM-DDTHH:MM:SSZ.
std::string isoUtc(int64_t seconds);
std::optional<int64_t> parseIsoUtc(std::string_view text);  // exactly that form, and a real date

constexpr int kMaxShifts = 8;
struct Shift { int64_t from = 0; int minutes = 0; bool operator==(const Shift&) const = default; };

// A zone name and its offsets, as the app sends them (X-EXT-2). Empty means UTC, to be labeled as such.
struct Zone {
  std::string name;
  std::vector<Shift> shifts;
  bool set() const { return !shifts.empty(); }
  // Before the first entry its offset applies too: the app's clock may be a little ahead.
  // After the last one, that offset stays in use.
  int offsetMinutes(int64_t utc) const;
  Civil local(int64_t utc) const { return civil(utc + int64_t(offsetMinutes(utc)) * 60); }
  std::string pack() const;                            // the same text the app sent
  static std::optional<Zone> parse(std::string_view text);
};

}  // namespace timing
