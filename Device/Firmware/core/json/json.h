// A small JSON writer and a strict, bounded parser (RFC 8259). No library: the device needs little,
// and every limit has to be visible.
#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace json {

// Appends to a string. Commas and escapes are its job; the caller keeps the nesting right.
// Damaged UTF-8 becomes U+FFFD, so that one bad byte cannot make the app refuse a page of notes.
class Writer {
 public:
  explicit Writer(std::string& out) : out_(out) {}
  Writer& object() { return open('{'); }
  Writer& endObject() { return close('}'); }
  Writer& array() { return open('['); }
  Writer& endArray() { return close(']'); }
  Writer& key(std::string_view name);
  Writer& value(std::string_view text);
  Writer& value(const char* text) { return value(std::string_view(text)); }
  Writer& value(bool b);
  Writer& value(int64_t n);
  Writer& value(uint64_t n);
  Writer& value(int n) { return value(int64_t(n)); }
  Writer& value(uint32_t n) { return value(uint64_t(n)); }
  Writer& value(double n);        // null if it is not finite
  Writer& value(const std::vector<std::string>& list);
  template <class T> Writer& member(std::string_view name, const T& v) { return key(name).value(v); }

 private:
  Writer& open(char c);
  Writer& close(char c);
  void separate();
  void quote(std::string_view text);
  std::string& out_;
  bool comma_ = false;
};

struct Limits {
  size_t bytes = 256 * 1024;
  int depth = 12;
  size_t values = 4096;
  bool repair = false;            // half a surrogate pair or a zero becomes U+FFFD instead of refusing everything
};

class Value {
 public:
  enum class Type : uint8_t { Null, False, True, Number, String, Array, Object };
  Type type = Type::Null;
  double number = 0;
  std::string text;                                       // of a String
  std::vector<Value> items;                               // of an Array, or the values of an Object
  std::vector<std::string> names;                         // of an Object, same order as items

  const Value* find(std::string_view name) const;         // null if absent or not an object
  bool isString() const { return type == Type::String; }
  bool isArray() const { return type == Type::Array; }
  bool isObject() const { return type == Type::Object; }
  bool isNumber() const { return type == Type::Number; }
  std::optional<bool> boolean() const;
  std::optional<int64_t> integer() const;                 // a whole number a double can hold exactly
};
// Nothing but one value and white space. Refuses doubled names, broken UTF-8 and anything over a limit.
std::optional<Value> parse(std::string_view text, const Limits& limits = {});

}  // namespace json
