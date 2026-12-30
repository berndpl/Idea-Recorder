#include "core/json/json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "core/text/text.h"
#include "core/text/utf8.h"

namespace json {

void Writer::separate() {
  if (comma_) out_ += ',';
  comma_ = true;
}
Writer& Writer::open(char c) { separate(), out_ += c, comma_ = false; return *this; }
Writer& Writer::close(char c) { out_ += c, comma_ = true; return *this; }
void Writer::quote(std::string_view s) {
  out_ += '"';
  for (size_t at = 0; at < s.size();) {
    const size_t n = text::wellFormed(s, at);
    const char c = s[at];
    if (!n) out_ += "\xef\xbf\xbd", at++;
    else if (n > 1) out_.append(s.substr(at, n)), at += n;
    else {
      at++;
      if (c == '"' || c == '\\') out_ += '\\', out_ += c;
      else if (c == '\n') out_ += "\\n";
      else if (uint8_t(c) < 0x20 || c == 0x7f) {
        char hex[8];
        std::snprintf(hex, sizeof hex, "\\u%04x", unsigned(uint8_t(c)));
        out_ += hex;
      } else out_ += c;
    }
  }
  out_ += '"';
}
Writer& Writer::key(std::string_view name) { separate(), quote(name), out_ += ':', comma_ = false; return *this; }
Writer& Writer::value(std::string_view s) { separate(), quote(s); return *this; }
Writer& Writer::value(bool b) { separate(), out_ += b ? "true" : "false"; return *this; }
Writer& Writer::value(int64_t n) { separate(), out_ += std::to_string(n); return *this; }
Writer& Writer::value(uint64_t n) { separate(), out_ += std::to_string(n); return *this; }
Writer& Writer::value(double n) {
  separate();
  char s[40];
  std::snprintf(s, sizeof s, "%.12g", n);
  out_ += std::isfinite(n) ? s : "null";
  return *this;
}
Writer& Writer::value(const std::vector<std::string>& list) {
  array();
  for (const std::string& s : list) value(std::string_view(s));
  return endArray();
}

const Value* Value::find(std::string_view name) const {
  if (type != Type::Object) return nullptr;
  for (size_t i = 0; i < names.size(); i++) if (names[i] == name) return &items[i];
  return nullptr;
}
std::optional<bool> Value::boolean() const {
  if (type == Type::True) return true;
  if (type == Type::False) return false;
  return std::nullopt;
}
std::optional<int64_t> Value::integer() const {
  if (type != Type::Number || std::fabs(number) > 9007199254740991.0 || std::trunc(number) != number) return std::nullopt;
  return int64_t(number);
}

namespace {
class Parser {
 public:
  Parser(std::string_view s, const Limits& limits) : s_(s), limits_(limits) {}
  bool whole(Value& out) { return value(out, 0) && (space(), at_ == s_.size()); }

 private:
  char peek() const { return at_ < s_.size() ? s_[at_] : '\0'; }
  bool take(char c) { return peek() == c && at_ < s_.size() ? (at_++, true) : false; }
  bool word(std::string_view w) { return s_.substr(at_, w.size()) == w ? (at_ += w.size(), true) : false; }
  void space() { while (peek() == ' ' || peek() == '\n' || peek() == '\r' || peek() == '\t') at_++; }
  static bool digit(char c) { return c >= '0' && c <= '9'; }

  bool value(Value& v, int depth) {
    if (++count_ > limits_.values) return false;
    space();
    switch (peek()) {
      case 'n': v.type = Value::Type::Null; return word("null");
      case 't': v.type = Value::Type::True; return word("true");
      case 'f': v.type = Value::Type::False; return word("false");
      case '"': v.type = Value::Type::String; return string(v.text);
      case '[': case '{': return depth < limits_.depth && list(v, depth);
      default: v.type = Value::Type::Number; return number(v.number);
    }
  }
  bool list(Value& v, int depth) {
    const bool object = s_[at_++] == '{';
    const char end = object ? '}' : ']';
    v.type = object ? Value::Type::Object : Value::Type::Array;
    space();
    if (take(end)) return true;
    do {
      if (object) {
        std::string name;
        space();
        if (peek() != '"' || !string(name) || v.find(name)) return false;
        space();
        if (!take(':')) return false;
        v.names.push_back(std::move(name));
      }
      v.items.emplace_back();
      if (!value(v.items.back(), depth + 1)) return false;
      space();
    } while (take(','));
    return take(end);
  }
  bool number(double& out) {
    const size_t from = at_;
    take('-');
    if (!digit(peek())) return false;
    if (!take('0')) while (digit(peek())) at_++;
    if (take('.')) {
      if (!digit(peek())) return false;
      while (digit(peek())) at_++;
    }
    if (peek() == 'e' || peek() == 'E') {
      at_++;
      if (peek() == '+' || peek() == '-') at_++;
      if (!digit(peek())) return false;
      while (digit(peek())) at_++;
    }
    if (at_ - from > 40) return false;
    out = std::strtod(std::string(s_.substr(from, at_ - from)).c_str(), nullptr);  // no program part sets a locale
    return std::isfinite(out);
  }
  bool hex(uint32_t& out) {
    out = 0;
    for (int i = 0; i < 4; i++) {
      const char c = peek();
      const int d = digit(c) ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
      if (d < 0) return false;
      out = out * 16 + uint32_t(d), at_++;
    }
    return true;
  }
  bool string(std::string& out) {
    at_++;
    while (at_ < s_.size()) {
      const char c = s_[at_];
      if (c == '"') return at_++, true;
      if (uint8_t(c) < 0x20) return false;
      if (c != '\\') {
        const size_t n = text::wellFormed(s_, at_);
        if (!n) return false;
        out.append(s_.substr(at_, n)), at_ += n;
        continue;
      }
      at_++;
      const char e = peek();
      at_++;
      if (e == 'u') {
        uint32_t code, low;
        if (!hex(code)) return false;
        if (code >= 0xd800 && code < 0xdc00) {
          const size_t back = at_;
          if (take('\\') && take('u') && hex(low) && low >= 0xdc00 && low <= 0xdfff) code = 0x10000 + ((code - 0xd800) << 10) + (low - 0xdc00);
          else at_ = back;
        }
        const bool half = code >= 0xd800 && code < 0xe000;
        if (half && !limits_.repair) return false;
        if (half || (!code && limits_.repair)) code = 0xfffd;
        text::append(out, code);
        continue;
      }
      static constexpr std::string_view from = "\"\\/bfnrt", to = "\"\\/\b\f\n\r\t";
      const size_t i = from.find(e);
      if (i == std::string_view::npos || at_ > s_.size()) return false;
      out += to[i];
    }
    return false;
  }

  std::string_view s_;
  const Limits& limits_;
  size_t at_ = 0, count_ = 0;
};
}  // namespace

std::optional<Value> parse(std::string_view text, const Limits& limits) {
  std::optional<Value> v(std::in_place);
  if (text.size() > limits.bytes || !Parser(text, limits).whole(*v)) v.reset();
  return v;
}

}  // namespace json
