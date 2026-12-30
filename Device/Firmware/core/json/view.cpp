#include "core/json/view.h"

#include <climits>

namespace json {

View View::parse(std::string_view text) {
  // A reply repeats the schema it was asked for, which is nested deeper than anything of our own.
  auto v = json::parse(text, {.bytes = 1 << 20, .depth = 24, .values = 16384, .repair = true});
  if (!v) return {};
  const auto root = std::make_shared<const Value>(std::move(*v));
  return {root, root.get()};
}

Kind View::kind() const {
  if (!value_) return Kind::None;
  switch (value_->type) {
    case Value::Type::Null: return Kind::Null;
    case Value::Type::False:
    case Value::Type::True: return Kind::Bool;
    case Value::Type::Number: return Kind::Number;
    case Value::Type::String: return Kind::String;
    case Value::Type::Array: return Kind::List;
    default: return Kind::Object;
  }
}
View View::operator[](std::string_view name) const {
  const Value* v = value_ ? value_->find(name) : nullptr;
  return v ? View(root_, v) : View();
}
bool View::each(const std::function<bool(View)>& item) const {
  if (kind() != Kind::List) return false;
  for (const Value& v : value_->items) if (!item({root_, &v})) return false;
  return true;
}
bool View::text(std::string& out) const {
  if (kind() != Kind::String) return false;
  out = value_->text;
  return true;
}
bool View::number(double& out) const {
  if (kind() != Kind::Number) return false;
  out = value_->number;
  return true;
}
bool View::truth(bool& out) const {
  const auto b = value_ ? value_->boolean() : std::nullopt;
  if (b) out = *b;
  return b.has_value();
}
bool View::integer(int& out) const {
  const auto n = value_ ? value_->integer() : std::nullopt;
  if (!n || *n < INT_MIN || *n > INT_MAX) return false;
  out = int(*n);
  return true;
}

std::string quote(std::string_view s) {
  std::string out;
  Writer(out).value(s);
  return out;
}

}  // namespace json
