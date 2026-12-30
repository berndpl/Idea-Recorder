#include "core/sync/extension.h"

#include "core/text/utf8.h"

namespace ext {

namespace {
std::string_view line(std::string_view& in) {
  const size_t end = in.find('\n');
  const std::string_view l = in.substr(0, end);
  in = end == std::string_view::npos ? std::string_view() : in.substr(end + 1);
  return l;
}
}  // namespace

bool validKey(std::string_view k) {
  if (k.size() < 20 || k.size() > 200 || !k.starts_with("sk-")) return false;
  for (char c : k) if (c <= ' ' || c > '~') return false;
  return true;
}

Write parseWrite(std::string_view in) {
  Write w;
  const bool tooLong = in.size() > kMaxWrite;
  const bool divided = in.find('\n') != std::string_view::npos;
  const std::string_view name = line(in);
  w.name = name.size() <= 32 && text::plainLine(name) ? std::string(name) : "?";
  static constexpr std::pair<std::string_view, Setting> names[] = {
      {"time", Setting::Time}, {"zone", Setting::Zone}, {"language", Setting::Language}, {"key", Setting::Key}};
  for (const auto& [n, s] : names) if (n == name) w.what = s;
  if (tooLong || !divided) return w;
  w.remove = in.empty();
  if (w.remove) return w.valid = w.what != Setting::Time, w;
  switch (w.what) {
    case Setting::Unknown: break;
    case Setting::Time: if (const auto t = timing::parseIsoUtc(in)) w.time = *t, w.valid = true; break;
    case Setting::Zone: if (auto z = timing::Zone::parse(in)) w.zone = std::move(*z), w.valid = true; break;
    case Setting::Language:
      w.valid = in == "en" || in == "de";
      w.language = in == "de" ? model::Language::German : model::Language::English;
      break;
    case Setting::Key: w.valid = validKey(in), w.key = w.valid ? std::string(in) : ""; break;
  }
  return w;
}

std::string reply(std::string_view name, Outcome o) {
  static const char* const words[] = {" ok", " error invalid", " error unknown", " error failed"};
  return std::string(name) + words[int(o)];
}

std::string describe(const Overview& o) {
  const auto set = [](bool b) { return b ? "set\n" : "none\n"; };
  return std::string("version 1\nkey ") + set(o.key) + "language " + (o.language == model::Language::German ? "de" : "en") +
         "\nzone " + set(o.zone);
}

}  // namespace ext
