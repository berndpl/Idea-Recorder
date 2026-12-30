#include "core/model/settings.h"

#include "core/radio/stations.h"

#include <charconv>

namespace model {

namespace {
// One line per setting: the only place to touch when a setting is added.
template <class S, class F> void each(S& s, F&& f) {
  f("face", s.face, 3), f("size", s.size, 1), f("margin", s.margin, 2), f("capitals", s.capitals, 1), f("navigation", s.navigation, 2);
  f("orientation", s.orientation, 2), f("ring", s.ring, 1), f("home", s.home, 1), f("volume", s.volume, 100);
  f("keys", s.keys, 1), f("theme", s.theme, 2), f("recsounds", s.recordingSounds, 1);
  f("style", s.style, 5), f("topictext", s.topicText, 2), f("sleep", s.sleepAfter, 3), f("consent", s.consent, 2);
  f("wifisync", s.wifiSync, 1), f("language", s.language, 1), f("station", s.station, radio::kStations - 1);
}
}  // namespace

std::string Settings::pack() const {
  std::string out;
  each(*this, [&](const char* name, const auto& v, int) { out += std::string(name) + "=" + std::to_string(int(v)) + "\n"; });
  return out + "perspective=" + perspective + "\n";
}

Settings Settings::unpack(std::string_view in) {
  Settings s;
  while (!in.empty()) {
    const size_t end = in.find('\n');
    const std::string_view line = in.substr(0, end);
    in = end == std::string_view::npos ? std::string_view() : in.substr(end + 1);
    const size_t eq = line.find('=');
    if (eq == std::string_view::npos) continue;
    const std::string_view name = line.substr(0, eq), value = line.substr(eq + 1);
    int n = -1;
    const auto r = std::from_chars(value.data(), value.data() + value.size(), n);
    const bool number = r.ec == std::errc() && r.ptr == value.data() + value.size();
    each(s, [&](const char* key, auto& v, int max) {
      if (name == key && number && n >= 0 && n <= max) v = std::decay_t<decltype(v)>(n);
    });
    if (name == "perspective" && (value == "classic" || value == "pressure-test" || value == "decided-open")) s.perspective = value;
  }
  if (s.volume < 20 || s.volume % 20) s.volume = Settings().volume;
  return s;
}

int Settings::sleepSeconds() const {
  static const int seconds[] = {60, 120, 300, 30};
  return seconds[int(sleepAfter)];
}

}  // namespace model
