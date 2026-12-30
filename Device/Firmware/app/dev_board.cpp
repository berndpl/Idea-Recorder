#include "app/dev_board.h"

#ifdef RECORDER_DEVELOPMENT
#include <charconv>
#include <cstdlib>

#include "core/model/networks.h"

namespace app {
namespace {
bool number(std::string_view s, int64_t& v) {
  const auto r = std::from_chars(s.data(), s.data() + s.size(), v);
  return !s.empty() && r.ec == std::errc() && r.ptr == s.data() + s.size();
}
}  // namespace

DevBoard::DevBoard(platform::Board& real, Console& port) : real_(real), port_(port), audio_(real), panel_(real), power_(real), net_(real) {}

const char* DevBoard::help() {
  return "SIGNAL 0|1\nBATTERY <mV>|real\nCLOCK <seconds since 1970>\nNETWORK <name>|<password> (after the next start)\n"
         "HOST <name>=<address>:<port>\nPANEL ok|busy\nRESTART\nCRASH";
}

size_t DevBoard::Audio::read(int16_t* s, size_t n) {
  const size_t got = real.audio().read(s, n);
  if (counting) for (size_t i = 0; i < got; i++) s[i] = int16_t(uint16_t(at + real.audio().lost() + i));
  at += uint32_t(got);
  return got;
}
bool DevBoard::Panel::show(const gfx::Canvas& c, platform::Refresh kind) {
  if (!busy) return failed = false, real.panel().show(c, kind);
  if (!failed) real.tasks().sleep(5000);             // as a panel that never becomes ready: once per start
  return failed = true, false;
}
platform::PowerState DevBoard::Power::read() {
  platform::PowerState s = real.power().read();
  if (const int mv = millivolts) s.millivolts = mv;
  return s;
}
std::unique_ptr<platform::Stream> DevBoard::Net::connect(const std::string& host, int port, bool encrypted, int64_t limitMs) {
  std::pair<std::string, int> to;
  {
    platform::Lock hold(*lock);
    const auto at = stand.find(host);
    if (at != stand.end()) to = at->second;
  }
  return to.second ? real.net().connect(to.first, to.second, false, limitMs) : real.net().connect(host, port, encrypted, limitMs);
}

void DevBoard::attach(std::function<std::string(std::string_view)> handler) {
  port_.attach([this, handler = std::move(handler)](std::string_view line) {
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.remove_suffix(1);
    std::string answer;
    if (obey(line, answer)) return answer;
    answer = handler(line);
    return line == "HELP" ? answer + "\n" + help() : answer;
  });
}

bool DevBoard::obey(std::string_view line, std::string& answer) {
  const size_t space = line.find(' ');
  const std::string_view what = line.substr(0, space), rest = space == line.npos ? std::string_view() : line.substr(space + 1);
  int64_t n = 0;
  bool ok = true;
  if (what == "SIGNAL") {
    ok = rest == "0" || rest == "1";
    if (ok) audio_.counting = rest == "1";
  } else if (what == "BATTERY") {
    ok = rest == "real" || (number(rest, n) && n >= 2500 && n <= 4400);
    if (ok) power_.millivolts = int(n);
  } else if (what == "CLOCK") {
    ok = number(rest, n) && n > 1700000000 && n < 4102444800;   // between the years 2023 and 2100
    if (ok) real_.clock().setUtc(n);
  } else if (what == "NETWORK") {
    const size_t bar = rest.find('|');
    std::string old;
    real_.store().get("networks", old);
    model::Networks all = model::Networks::unpack(old);
    ok = bar != rest.npos && bar;
    if (ok) all.put(std::string(rest.substr(0, bar)), std::string(rest.substr(bar + 1)), true), ok = real_.store().set("networks", all.pack());
  } else if (what == "HOST") {
    const size_t is = rest.find('='), colon = rest.rfind(':');
    ok = is != rest.npos && colon != rest.npos && colon > is && number(rest.substr(colon + 1), n) && n > 0 && n < 65536;
    platform::Lock hold(*net_.lock);
    if (ok) net_.stand[std::string(rest.substr(0, is))] = {std::string(rest.substr(is + 1, colon - is - 1)), int(n)};
  } else if (what == "PANEL") {
    ok = rest == "ok" || rest == "busy";
    if (ok) panel_.busy = rest == "busy";
  } else if (what == "RESTART") {
    power_.restart();
  } else if (what == "CRASH") {
    std::abort();
  } else {
    return false;
  }
  return answer = ok ? "OK" : "ERR value", true;
}

}  // namespace app
#endif
