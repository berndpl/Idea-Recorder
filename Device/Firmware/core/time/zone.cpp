#include "core/time/zone.h"

#include <charconv>
#include <cstdio>

#include "core/text/utf8.h"

namespace timing {

// The calendar arithmetic here and in civil() is Howard Hinnant's, in the public domain:
// https://howardhinnant.github.io/date_algorithms.html
int64_t daysFromCivil(int year, int month, int day) {
  const int64_t y = int64_t(year) - (month <= 2);
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const int64_t ofEra = y - era * 400;
  const int64_t ofYear = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  return era * 146097 + ofEra * 365 + ofEra / 4 - ofEra / 100 + ofYear - 719468;
}

int daysInMonth(int year, int month) {
  static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month < 1 || month > 12) return 0;
  const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
  return days[month - 1] + (month == 2 && leap);
}

Civil civil(int64_t t) {
  int64_t days = t / 86400, rest = t % 86400;
  if (rest < 0) rest += 86400, days--;
  const int64_t z = days + 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const int64_t ofEra = z - era * 146097;
  const int64_t yearOfEra = (ofEra - ofEra / 1460 + ofEra / 36524 - ofEra / 146096) / 365;
  const int64_t ofYear = ofEra - (365 * yearOfEra + yearOfEra / 4 - yearOfEra / 100);
  const int64_t mp = (5 * ofYear + 2) / 153;
  Civil c;
  c.day = int(ofYear - (153 * mp + 2) / 5 + 1);
  c.month = int(mp < 10 ? mp + 3 : mp - 9);
  c.year = int(yearOfEra + era * 400 + (c.month <= 2));
  c.hour = int(rest / 3600), c.minute = int(rest % 3600 / 60), c.second = int(rest % 60);
  c.weekday = int(((days % 7) + 11) % 7);
  return c;
}

int64_t seconds(const Civil& c) {
  return daysFromCivil(c.year, c.month, c.day) * 86400 + c.hour * 3600 + c.minute * 60 + c.second;
}

std::string isoUtc(int64_t t) {
  const Civil c = civil(t);
  char out[48];
  std::snprintf(out, sizeof out, "%04d-%02d-%02dT%02d:%02d:%02dZ", c.year, c.month, c.day, c.hour, c.minute, c.second);
  return out;
}

std::optional<int64_t> parseIsoUtc(std::string_view s) {
  static constexpr std::string_view form = "dddd-dd-ddTdd:dd:ddZ";
  if (s.size() != form.size()) return std::nullopt;
  for (size_t i = 0; i < s.size(); i++)
    if (form[i] == 'd' ? s[i] < '0' || s[i] > '9' : s[i] != form[i]) return std::nullopt;
  const auto number = [&](size_t at, size_t n) { int v = 0; for (size_t i = at; i < at + n; i++) v = v * 10 + (s[i] - '0'); return v; };
  Civil c;
  c.year = number(0, 4), c.month = number(5, 2), c.day = number(8, 2);
  c.hour = number(11, 2), c.minute = number(14, 2), c.second = number(17, 2);
  if (c.year < 1970 || c.day < 1 || c.day > daysInMonth(c.year, c.month) || c.hour > 23 || c.minute > 59 || c.second > 59)
    return std::nullopt;
  return seconds(c);
}

int Zone::offsetMinutes(int64_t utc) const {
  if (shifts.empty()) return 0;
  int minutes = shifts.front().minutes;
  for (const Shift& s : shifts) if (s.from <= utc) minutes = s.minutes;
  return minutes;
}

std::string Zone::pack() const {
  std::string out = name;
  for (const Shift& s : shifts) out += "\n" + isoUtc(s.from) + " " + std::to_string(s.minutes);
  return out;
}

std::optional<Zone> Zone::parse(std::string_view text) {
  if (!text.empty() && text.back() == '\n') text.remove_suffix(1);
  Zone z;
  const auto line = [&] {
    const size_t end = text.find('\n');
    const std::string_view l = text.substr(0, end);
    text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
    return l;
  };
  const std::string_view name = line();
  if (name.empty() || name.size() > 64 || !text::plainLine(name)) return std::nullopt;
  z.name = name;
  while (!text.empty()) {
    const std::string_view l = line();
    if (z.shifts.size() == kMaxShifts || l.size() < 22 || l[20] != ' ') return std::nullopt;
    const auto from = parseIsoUtc(l.substr(0, 20));
    Shift s;
    const char* end = l.data() + l.size();
    const auto r = std::from_chars(l.data() + 21, end, s.minutes);
    if (!from || r.ec != std::errc() || r.ptr != end || s.minutes < -720 || s.minutes > 840) return std::nullopt;
    s.from = *from;
    if (!z.shifts.empty() && s.from <= z.shifts.back().from) return std::nullopt;
    z.shifts.push_back(s);
  }
  if (z.shifts.empty()) return std::nullopt;
  return z;
}

}  // namespace timing
