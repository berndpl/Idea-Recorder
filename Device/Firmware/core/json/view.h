// Convenient reading of a parsed reply: a missing member is an empty View, so a chain of names needs one check at the end.
// Made for the replies of online services, hence a little more patient than json::parse alone: half a surrogate pair
// becomes U+FFFD, because one broken emoji must not lose a transcript that was paid for.
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "core/json/json.h"

namespace json {

enum class Kind : uint8_t { None, Null, Bool, Number, String, List, Object };

class View {
 public:
  View() = default;
  static View parse(std::string_view text);                   // empty if it is not one complete, valid value

  Kind kind() const;
  explicit operator bool() const { return value_ != nullptr; }
  View operator[](std::string_view name) const;               // empty if absent or not an object
  bool each(const std::function<bool(View)>& item) const;     // false if not a list, or as soon as item() is
  bool text(std::string& out) const;                          // false if not a string
  bool number(double& out) const;
  bool truth(bool& out) const;
  bool integer(int& out) const;                               // false for fractions, too

 private:
  View(std::shared_ptr<const Value> root, const Value* value) : root_(std::move(root)), value_(value) {}
  std::shared_ptr<const Value> root_;
  const Value* value_ = nullptr;
};

std::string quote(std::string_view s);                        // with the quotation marks

}  // namespace json
