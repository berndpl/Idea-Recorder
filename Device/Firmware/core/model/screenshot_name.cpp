#include "core/model/screenshot_name.h"

#include <chrono>
#include <cstdio>

namespace model {

namespace {
constexpr std::string_view kStart = "screenshot-", kEnd = ".png";
bool digit(char c) { return c >= '0' && c <= '9'; }
bool plain(char c) { return digit(c) || (c >= 'a' && c <= 'z'); }
}  // namespace

std::string screenshotName(uint32_t counter, int64_t localTime, std::string_view label) {
  char text[48];
  std::snprintf(text, sizeof text, "%04u", unsigned(counter));
  std::string name = std::string(kStart) + text;
  constexpr int64_t kEndOf9999 = 253402300799;
  if (localTime > 0 && localTime <= kEndOf9999) {
    const int days = int(localTime / 86400), minutes = int(localTime % 86400 / 60);
    const std::chrono::year_month_day d{std::chrono::sys_days(std::chrono::days(days))};
    std::snprintf(text, sizeof text, "-%04d%02u%02u-%02d%02d", int(d.year()), unsigned(d.month()), unsigned(d.day()),
                  minutes / 60, minutes % 60);
    name += text;
  }
  bool gap = true;                       // a hyphen is written only before the next good character
  for (char c : label) {
    if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    if (!plain(c)) { gap = true; continue; }
    if (name.size() + (gap ? 2 : 1) + kEnd.size() > kLongestScreenshotName) break;
    if (gap) name += '-';
    name += c, gap = false;
  }
  return name += kEnd;
}

bool validScreenshotName(std::string_view name) {
  if (name.size() > kLongestScreenshotName || !name.starts_with(kStart) || !name.ends_with(kEnd)) return false;
  if (name.size() < kStart.size() + kEnd.size()) return false;
  name = name.substr(kStart.size(), name.size() - kStart.size() - kEnd.size());
  size_t digits = 0;
  while (digits < name.size() && digit(name[digits])) digits++;
  if (digits < 4 || digits > 20) return false;
  for (size_t i = digits; i < name.size(); i++) {
    const bool hyphen = name[i] == '-';
    if (!hyphen && (i == digits || !plain(name[i]))) return false;
    if (hyphen && (i + 1 == name.size() || name[i + 1] == '-')) return false;
  }
  return true;
}

}  // namespace model
