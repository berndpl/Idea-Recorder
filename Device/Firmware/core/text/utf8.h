// Strict checks for text that comes from outside. core/text/text.h is the forgiving side, for drawing.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace text {
// Length in bytes of the well-formed character at `at`, or 0 (Unicode 15, table 3-7).
inline size_t wellFormed(std::string_view s, size_t at) {
  const auto b = [&](size_t i) { return at + i < s.size() ? uint8_t(s[at + i]) : uint8_t(0); };
  const auto tail = [&](size_t i) { return (b(i) & 0xc0) == 0x80; };
  const uint8_t a = b(0);
  if (at >= s.size()) return 0;
  if (a < 0x80) return 1;
  if (a >= 0xc2 && a <= 0xdf) return tail(1) ? 2 : 0;
  if (a >= 0xe0 && a <= 0xef) {
    if (!tail(1) || !tail(2) || (a == 0xe0 && b(1) < 0xa0) || (a == 0xed && b(1) > 0x9f)) return 0;
    return 3;
  }
  if (a >= 0xf0 && a <= 0xf4) {
    if (!tail(1) || !tail(2) || !tail(3) || (a == 0xf0 && b(1) < 0x90) || (a == 0xf4 && b(1) > 0x8f)) return 0;
    return 4;
  }
  return 0;
}
inline bool validUtf8(std::string_view s) {
  for (size_t at = 0; at < s.size();) {
    const size_t n = wellFormed(s, at);
    if (!n) return false;
    at += n;
  }
  return true;
}
inline size_t characters(std::string_view s) {   // of valid text
  size_t n = 0;
  for (char c : s) n += (uint8_t(c) & 0xc0) != 0x80;
  return n;
}
// Valid text without control characters: safe as one line of a list, a reply or a screen.
inline bool plainLine(std::string_view s) {
  for (char c : s) if (uint8_t(c) < 0x20 || c == 0x7f) return false;
  return validUtf8(s);
}
}  // namespace text
