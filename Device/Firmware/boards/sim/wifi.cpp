#include "boards/sim/wifi.h"

#include <algorithm>

namespace sim {

namespace { constexpr int64_t kGiveUp = 14000; }

bool Wifi::pass(int64_t ms) {
  for (const int64_t end = clock_.ms() + ms; clock_.ms() < end;) {
    if (cancelled_) return false;
    tasks_.sleep(std::min<int64_t>(10, end - clock_.ms()));
  }
  return !cancelled_;
}
std::vector<platform::Network> Wifi::scan() {
  cancelled_ = false, radio = true;
  note("scan");
  std::vector<platform::Network> found;
  if (!pass(scanMs)) return found;
  std::lock_guard hold(lock_);
  for (const AccessPoint& p : points_) if (p.inRange && !p.hidden) found.push_back({p.name, p.rssi, p.password.empty()});
  std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.rssi > b.rssi; });
  return found;
}
platform::Join Wifi::join(const std::string& name, const std::string& password) {
  radio = true;
  note("join " + name);
  AccessPoint point;
  {
    std::lock_guard hold(lock_);
    link_ = {};
    const auto at = std::find_if(points_.begin(), points_.end(), [&](const auto& p) { return p.name == name && p.inRange; });
    if (at == points_.end()) return platform::Join::NotFound;
    point = *at;
  }
  if (!pass(point.joinMs)) return platform::Join::Cancelled;
  if (point.password != password) return platform::Join::Refused;
  if (point.silent) return pass(kGiveUp - point.joinMs) ? platform::Join::NoAnswer : platform::Join::Cancelled;
  std::lock_guard hold(lock_);
  for (const AccessPoint& p : points_) if (p.name == name && !p.inRange) return platform::Join::NoAnswer;  // went away meanwhile
  link_ = {true, name, point.address, point.rssi};
  return platform::Join::Ok;
}
void Wifi::leave() {
  note("leave");
  radio = false;
  std::lock_guard hold(lock_);
  link_ = {};
}
platform::Link Wifi::link() { std::lock_guard hold(lock_); return link_; }
bool Wifi::networkTime(int64_t& utc) {
  note("time");
  if (!time || !link().up) return false;
  utc = time;
  return true;
}
void Wifi::set(std::vector<AccessPoint> points) { std::lock_guard hold(lock_); points_ = std::move(points); }
void Wifi::drop() { std::lock_guard hold(lock_); link_ = {}; }
std::vector<std::string> Wifi::log() { std::lock_guard hold(lock_); return log_; }

}  // namespace sim
