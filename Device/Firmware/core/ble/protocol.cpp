#include "core/ble/protocol.h"

#include <charconv>

#include "core/time/zone.h"

namespace ble {

namespace {
bool number(std::string_view s, uint32_t& out) {
  const auto r = std::from_chars(s.data(), s.data() + s.size(), out);
  return !s.empty() && s.size() <= 10 && r.ec == std::errc() && r.ptr == s.data() + s.size();
}
}  // namespace

Command parse(std::string_view in) {
  Command c;
  if (in.size() > kMaxCommand) return c;
  std::string_view word[5];
  size_t n = 0;
  for (;;) {
    if (n == 5) return c;
    const size_t end = in.find(' ');
    word[n++] = in.substr(0, end);
    if (end == std::string_view::npos) break;
    in.remove_prefix(end + 1);
  }
  const bool note = n > 1 && number(word[1], c.number) && c.number > 0;
  if (word[0] == "list" && n == 1) c.verb = Verb::List;
  if (word[0] == "stop" && n == 1) c.verb = Verb::Stop;
  if (word[0] == "text" && n == 2 && note) c.verb = Verb::Text;
  if (word[0] == "get" && n == 4 && note && number(word[2], c.offset)) {
    c.codec = word[3] == "best" ? Codec::Best : word[3] == "pcm" ? Codec::Pcm : Codec::Mp3;
    if (c.codec != Codec::Mp3 || word[3] == "mp3") c.verb = Verb::Get;
  }
  if (word[0] == "delete" && n == 3 && note) {
    const auto t = timing::parseIsoUtc(word[2]);
    if (t) c.created = *t;
    if ((t && *t > 0) || word[2] == "-") c.verb = Verb::Delete;
  }
  return c;
}

std::string header(const Header& h, size_t room) {
  const auto build = [&](uint32_t samples, uint32_t rate) {
    std::string s = std::string("H") + h.kind;
    for (uint32_t v : {h.number, h.bytes, samples, rate, h.start}) s += " " + std::to_string(v);
    return s;
  };
  std::string s = build(h.samples, h.rate);
  if (s.size() > room) s = build(0, 0);
  return s.size() > room ? std::string() : s;
}
std::string dataHead(uint32_t o) { return {'D', char(o & 255), char(o >> 8 & 255), char(o >> 16 & 255), char(o >> 24 & 255)}; }
std::string done() { return "Eok"; }
std::string error(std::string_view reason) { return "Eerror " + std::string(reason); }

std::string listLine(uint32_t n, uint32_t bytes, int64_t created, bool hasText) {
  return std::to_string(n) + " " + std::to_string(bytes) + " " + (created ? timing::isoUtc(created) : "-") + (hasText ? " 1\n" : " 0\n");
}

}  // namespace ble
