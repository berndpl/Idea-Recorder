// Text lines in and out.
#pragma once
#include <string>
#include <string_view>

namespace w154 {

// Collects bytes into lines of bounded length. A longer line is dropped whole.
class LineReader {
 public:
  bool add(char c, std::string& line) {
    if (c != '\n' && c != '\r') {
      if (text_.size() < kLimit) text_ += c;
      else tooLong_ = true;
      return false;
    }
    line.swap(text_);
    text_.clear();
    const bool good = !tooLong_ && !line.empty();
    tooLong_ = false;
    return good;
  }

 private:
  static constexpr size_t kLimit = 256;
  std::string text_;
  bool tooLong_ = false;
};

// What a release image may print of a log line: only its category, "[Card]" of "[Card] slow write 120 ms" (spec 6.6).
// Anything that does not start with a short plain word in brackets gives nothing.
inline std::string_view category(std::string_view line) {
  const size_t end = line.find(']');
  if (line.empty() || line[0] != '[' || end == std::string_view::npos || end < 2 || end > 16) return {};
  for (char c : line.substr(1, end - 1))
    if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'))) return {};
  return line.substr(0, end + 1);
}

}  // namespace w154
