#include "core/radio/icy.h"

#include <algorithm>
#include <charconv>
#include <cstring>

#include "core/text/text.h"

namespace radio {

int interval(std::string_view h) {
  if (h.empty()) return 0;
  int v = 0;
  const auto r = std::from_chars(h.data(), h.data() + h.size(), v);
  return r.ec == std::errc() && r.ptr == h.data() + h.size() && (v == 0 || (v >= 256 && v <= 1'000'000)) ? v : -1;
}

std::string clean(std::string_view s) {
  bool utf8 = true;
  for (size_t at = 0; at < s.size();) {
    const size_t start = at;
    if (text::next(s, at) == 0xFFFD && s.substr(start, 3) != "\xEF\xBF\xBD") utf8 = false;
  }
  std::string out;
  for (size_t at = 0; at < s.size();) {
    const uint32_t c = utf8 ? text::next(s, at) : uint8_t(s[at++]);
    if (c >= 0x20 && !(c >= 0x7F && c < 0xA0)) text::append(out, c);
  }
  out = std::string(text::clip(out, 200));
  while (!out.empty() && out.back() == ' ') out.pop_back();
  out.erase(0, out.find_first_not_of(' ') == std::string::npos ? out.size() : out.find_first_not_of(' '));
  return out;
}

void Icy::take(const std::string& block) {
  static constexpr std::string_view kName = "StreamTitle='";
  const std::string_view b = std::string_view(block).substr(0, std::min(block.find('\0'), block.size()));
  const size_t at = b.find(kName);
  if (at == std::string_view::npos) return;
  const std::string_view rest = b.substr(at + kName.size());
  size_t end = rest.find("';");                   // a title may contain an apostrophe of its own
  if (end == std::string_view::npos) end = rest.rfind('\'');
  if (end == std::string_view::npos) return;
  std::string t = clean(rest.substr(0, end));
  if (first_ && !t.empty()) {
    first_ = false, title_ = std::move(t), changed_ = true;
  } else if (t != (coming_.empty() ? title_ : coming_.back().title)) {
    if (coming_.size() >= 16) coming_.pop_front();  // a server that sends nothing but titles
    coming_.push_back({passed_, std::move(t)});
  }
}

void Icy::heard(uint64_t bytes) {
  while (!coming_.empty() && coming_.front().at <= bytes) {
    if (coming_.front().title != title_) title_ = std::move(coming_.front().title), changed_ = true;
    coming_.pop_front();
  }
}

size_t Icy::feed(uint8_t* data, size_t size) {
  if (!interval_) return passed_ += size, size;
  size_t out = 0;
  for (size_t at = 0; at < size;) {
    if (meta_) {
      const size_t n = std::min(size - at, size_t(meta_));
      block_.append(reinterpret_cast<const char*>(data + at), n);
      at += n, meta_ -= uint32_t(n);
      if (!meta_) take(block_), left_ = interval_;
    } else if (left_) {
      const size_t n = std::min(size - at, size_t(left_));
      std::memmove(data + out, data + at, n);
      out += n, at += n, passed_ += n, left_ -= uint32_t(n);
    } else {
      meta_ = uint32_t(data[at++]) * 16, block_.clear();
      if (!meta_) left_ = interval_;
    }
  }
  return out;
}

}  // namespace radio
