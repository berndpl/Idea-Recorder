#include "core/ui/format.h"

#include "core/ui/strings.h"

namespace ui {

std::string two(int n) { return (n < 10 ? "0" : "") + std::to_string(n); }
std::string clockTime(int64_t t) { const Civil c = civil(t); return two(c.hour) + ":" + two(c.minute); }
std::string shortDate(int64_t t) {
  const Civil c = civil(t);
  return two(c.month) + "-" + two(c.day) + " " + clockTime(t);
}

std::string age(int64_t created, int64_t now, uint32_t number, model::Language l) {
  if (!created || !now) return "#" + std::to_string(number);
  const int64_t s = now - created, days = s / 86400;
  if (s < 60) return std::string(tr(S::JustNow, l));       // also a time slightly ahead, after the clock was corrected
  if (s < 3600) return std::to_string(s / 60) + "m";
  if (s < 86400) return std::to_string(s / 3600) + "h";
  if (days < 14) return std::to_string(days) + "d";
  if (days < 365) return std::to_string(days / 7) + "w";
  return std::to_string(days / 365) + "y";
}

std::string duration(uint32_t s) {
  if (s >= 3600) return std::to_string(s / 3600) + ":" + two(int(s / 60 % 60)) + ":" + two(int(s % 60));
  return std::to_string(s / 60) + ":" + two(int(s % 60));
}

std::string bytes(uint64_t n) {
  // Decimal units, as printed on cards. One decimal only for gigabytes.
  if (n >= 1000000000ull) {
    const uint64_t tenths = n / 100000000ull;
    return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) + " GB";
  }
  if (n >= 1000000) return std::to_string(n / 1000000) + " MB";
  return std::to_string((n + 999) / 1000) + " KB";
}

std::string languageSign(std::string_view code) {
  // Only where the country's code (ISO 3166-1) is another one and hardly anyone would know the language's (ISO 639-1).
  static constexpr struct { std::string_view language, sign; } kOther[] = {
      {"ja", "JP"}, {"ko", "KR"}, {"zh", "CN"}, {"cs", "CZ"}, {"da", "DK"}, {"el", "GR"}, {"sv", "SE"}, {"uk", "UA"}, {"vi", "VN"},
      {"he", "IL"}, {"fa", "IR"}, {"hi", "IN"}, {"et", "EE"}, {"sl", "SI"}, {"nb", "NO"}, {"nn", "NO"}};
  for (const auto& o : kOther) if (o.language == code) return std::string(o.sign);
  std::string s(code);
  for (char& c : s) if (c >= 'a' && c <= 'z') c = char(c - 32);
  return s;
}

}  // namespace ui
