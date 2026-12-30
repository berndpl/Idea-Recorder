#include "services/device_settings.h"

namespace services {

namespace {
constexpr const char *kZone = "zone", *kNetworkTime = "nettime";
}

DeviceSettings::DeviceSettings(platform::Board& board, SyncHost& host) : board_(board), host_(host), writing_(board.tasks().mutex()), lock_(board.tasks().mutex()) {
  std::string s;
  platform::Store& store = board.store();
  if (store.get(kZone, s)) if (auto z = timing::Zone::parse(s)) zone_ = *z;
  int64_t now = 0;
  if (store.get(kNetworkTime, s) && board.clock().utc(now))
    if (const auto t = timing::parseIsoUtc(s); t && *t <= now) networkTime_ = *t;
}

bool DeviceSettings::keep(const char* key, const std::string& value) {
  std::string old;
  if (!board_.store().get(key, old)) return value.empty() || board_.store().set(key, value);
  if (old == value) return true;                       // saves flash wear: the app sends the zone often
  return value.empty() ? board_.store().remove(key) : board_.store().set(key, value);
}

std::string DeviceSettings::apply(std::string_view written) {
  const ext::Write w = ext::parseWrite(written);
  if (w.what == ext::Setting::Unknown) return ext::reply(w.name, ext::Outcome::Unknown);
  if (!w.valid) return ext::reply(w.name, ext::Outcome::Invalid);
  bool ok = false;
  // The application's part comes first and without the lock: it may ask back.
  if (w.what == ext::Setting::Key) ok = host_.setKey(w.key);
  if (w.what == ext::Setting::Language) ok = host_.setLanguage(w.language);
  platform::Lock one(*writing_);
  const auto put = [&](auto& value, auto next) { platform::Lock hold(*lock_); value = std::move(next); };
  switch (w.what) {
    case ext::Setting::Time: {
      int64_t now;
      if (!lastNetworkTime() || !board_.clock().utc(now)) board_.clock().setUtc(w.time);
      ok = true;                                       // ignoring it is the stated behavior, not an error
      break;
    }
    case ext::Setting::Zone:
      if ((ok = keep(kZone, w.remove ? "" : w.zone.pack()))) put(zone_, w.zone);
      break;
    default: break;
  }
  return ext::reply(w.name, ok ? ext::Outcome::Ok : ext::Outcome::Failed);
}

std::string DeviceSettings::describe() {
  ext::Overview o;
  o.key = host_.key().configured;
  o.language = host_.language();
  platform::Lock hold(*lock_);
  o.zone = zone_.set();
  return ext::describe(o);
}
timing::Zone DeviceSettings::zone() { platform::Lock hold(*lock_); return zone_; }

void DeviceSettings::networkTime(int64_t utc) {
  platform::Lock one(*writing_);
  board_.clock().setUtc(utc);
  { platform::Lock hold(*lock_); networkTime_ = utc; }
  board_.store().set(kNetworkTime, timing::isoUtc(utc));   // without it the next start only asks once more
}
int64_t DeviceSettings::lastNetworkTime() { platform::Lock hold(*lock_); return networkTime_; }

void DeviceSettings::forget() {
  platform::Lock one(*writing_);
  // The last two are from versions until 2026-12-30: a weather place, and the address of a server at home.
  for (const char* key : {kZone, kNetworkTime, "place", "dashboard"}) board_.store().remove(key);
  platform::Lock hold(*lock_);
  zone_ = {}, networkTime_ = 0;
}

}  // namespace services
