#include "core/model/networks.h"

#include <algorithm>
#include <charconv>

#include "core/text/utf8.h"

namespace model {

bool validNetworkName(std::string_view n) { return !n.empty() && n.size() <= 32 && text::plainLine(n); }
bool validNetworkPassword(std::string_view p) { return (p.empty() || (p.size() >= 8 && p.size() <= 63)) && text::plainLine(p); }

const SavedNetwork* Networks::find(std::string_view name) const {
  for (const SavedNetwork& n : list_) if (n.name == name) return &n;
  return nullptr;
}
NetworkCheck Networks::check(std::string_view name, std::string_view password) const {
  if (!validNetworkName(name) || !validNetworkPassword(password)) return NetworkCheck::Invalid;
  return !find(name) && list_.size() >= kMaxNetworks ? NetworkCheck::Full : NetworkCheck::Ok;
}
std::string Networks::passwordFor(std::string_view name, std::string_view given) const {
  const SavedNetwork* known = given.empty() ? find(name) : nullptr;
  return known ? known->password : std::string(given);
}
bool Networks::put(std::string_view name, std::string_view password, bool now) {
  if (check(name, password) != NetworkCheck::Ok) return false;
  const std::string kept = passwordFor(name, password);
  if (const SavedNetwork* known = find(name)) list_[size_t(known - list_.data())].password = kept;
  else list_.push_back({std::string(name), kept});
  if (now) used(name);
  return true;
}
void Networks::used(std::string_view name) {
  const auto at = std::find_if(list_.begin(), list_.end(), [&](const SavedNetwork& n) { return n.name == name; });
  if (at != list_.end()) std::rotate(list_.begin(), at, at + 1);
}
bool Networks::remove(std::string_view name) {
  return std::erase_if(list_, [&](const SavedNetwork& n) { return n.name == name; }) > 0;
}

// Lengths instead of separators, because a name may hold any sign.
std::string Networks::pack() const {
  std::string out = "1\n";
  for (const SavedNetwork& n : list_)
    out += std::to_string(n.name.size()) + " " + std::to_string(n.password.size()) + "\n" + n.name + n.password;
  return out;
}
Networks Networks::unpack(std::string_view in) {
  Networks out;
  if (!in.starts_with("1\n")) return out;
  in.remove_prefix(2);
  while (!in.empty()) {
    size_t name = 0, password = 0;
    const char* end = in.data() + in.size();
    auto r = std::from_chars(in.data(), end, name);
    if (r.ec != std::errc() || r.ptr == end || *r.ptr != ' ') return {};
    r = std::from_chars(r.ptr + 1, end, password);
    if (r.ec != std::errc() || r.ptr == end || *r.ptr != '\n' || name > 32 || password > 63) return {};
    in.remove_prefix(size_t(r.ptr + 1 - in.data()));
    if (in.size() < name + password || out.find(in.substr(0, name)) || !out.put(in.substr(0, name), in.substr(name, password), false)) return {};
    in.remove_prefix(name + password);
  }
  return out;
}

}  // namespace model
