// Takes a radio stream apart: sound, and the program titles that lie between it at fixed distances.
#pragma once
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>

namespace radio {

class Icy {
 public:
  // Between two titles the server sends this many bytes of sound. Zero: a station without titles.
  explicit Icy(uint32_t interval = 0) : interval_(interval), left_(interval) {}
  // Takes the titles out of what arrived. The sound then lies at the start of `data`; the result says how much it is.
  size_t feed(uint8_t* data, size_t size);
  // A title belongs to the sound after it, which is heard up to 10 s after it arrived. So it waits until that much sound,
  // counted from the start, has been played. The very first one shows at once.
  void heard(uint64_t bytes);
  uint64_t passed() const { return passed_; }     // sound bytes handed on so far
  const std::string& title() const { return title_; }
  bool changed() { const bool c = changed_; changed_ = false; return c; }
 private:
  void take(const std::string& block);
  uint32_t interval_, left_, meta_ = 0;
  std::string block_, title_;
  struct Coming { uint64_t at; std::string title; };
  std::deque<Coming> coming_;
  uint64_t passed_ = 0;
  bool first_ = true;
  bool changed_ = false;
};

// 0 if absent; a value no server uses, such as 5 or 10 million, is refused with -1.
int interval(std::string_view header);
// Valid UTF-8 without control characters, at most 200 bytes. Text that is not UTF-8 is read as Latin-1.
std::string clean(std::string_view title);

}  // namespace radio
