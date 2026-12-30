#include "tools/sim/script.h"

#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <sstream>

#include "tests/support/card_check.h"

namespace script {

namespace {
// The numbers of app::Place, by name. "asleep" is no place: then nothing answers.
const char* const kPlaces[] = {"home", "explain", "note", "menu", "playing", "details", "part", "sheet", "battery", "storage", "deleteall",
                               "ask", "reset", "resetcard", "resetend", "connect", "radio", "nocard", "charge", "unsupported"};
std::string number(const std::string& key, const std::string& value) {
  if (key == "place") for (size_t i = 0; i < std::size(kPlaces); i++) if (value == kPlaces[i]) return std::to_string(i);
  return value;
}
}  // namespace

const char* Runner::help() {
  return "Buttons   select [ms] | switch [ms] | double select|switch | both [ms] | down select|switch | up select|switch\n"
         "Time      wait <ms> | settle | until <key> <value> [limit ms] | asleep [limit ms] | awake\n"
         "Look      shot <name> | expect <key> <value> | status | ask <console command> | lines <text>\n"
         "          before | nothing       (a press between them must have no effect)\n"
         "Around    battery <mV> | computer on|off | card in|out|locked|faulty | sound speech|silence|broken\n"
         "          before the start: card full | card foreign | card lose|damage <number>\n"
         "          wifi add <name> <password> | wifi gone | wifi back | clock lost | clock <utc> | server <host:port> <local port>\n"
         "          around wifi phone computer problem key yes no wrong silent far | set <setting> <n> | lacking <what>\n"
         "          air <name> <password> | phone pair | phone send <name> <password> | phone ask <command> | phone freeze | phone gone | online|radio <mode>\n"
         "Check     calls none|some <host> | holds|lost <text> | quietlog <text> | panel dead|ok | lower|upper [ms]\n"
         "Power     power on|off | restart\n"
         "Keys of status: place sheet position focus page notes recording wifi ble online settled uptime wake";
}

Runner::Marks Runner::marks() {
  sim::Device& d = k_.d;
  Marks m{size_t(d.panel_.count), 0, d.lit.size(), size_t(d.card_.writeCalls), d.wifi_.log().size()};
  std::lock_guard hold(d.audio_.m);
  for (const auto& p : d.audio_.played) m.sounds += p.samples.size();
  return m;
}

Result Runner::obey(const std::string& line) {
  Result r = run(line);
  if (r.ok && !r.answer) r.text.clear();
  return r;
}

Result Runner::run(const std::string& line) {
  std::istringstream in(line);
  std::string what, a, b;
  in >> what;
  if (what.empty() || what[0] == '#') return {};
  const auto number = [&](int64_t otherwise) { int64_t n; return in >> n ? n : otherwise; };
  auto& d = k_.d;
  if (what == "select") { k_.select(number(60)); return {}; }
  if (what == "switch") { k_.other(number(60)); return {}; }
  if (what == "double") { in >> a; k_.twice(a == "select"); return {}; }
  if (what == "both") { k_.both(number(300)); return {}; }
  if (what == "down" || what == "up") { in >> a; d.button(k_.lower(a == "select"), what == "down"); return {}; }
  if (what == "wait") { d.run(number(1000)); return {}; }
  if (what == "settle") return {k_.settle(), "the screen did not come to rest"};
  if (what == "until") {
    in >> a >> b;
    b = ::script::number(a, b);
    const int64_t end = d.nowMs() + number(60000);
    while (std::to_string(k_.value(a)) != b) {
      if (d.nowMs() >= end) return {false, a + " is " + std::to_string(k_.value(a)) + ", expected " + b};
      d.run(100);
    }
    return {};
  }
  if (what == "asleep") return {d.until([&] { return d.asleep(); }, number(120000), 200), "still awake"};
  if (what == "awake") return {d.until([&] { return d.awake(); }, 5000), "still asleep"};
  if (what == "shot") {
    in >> a;
    if (d.awake() && !frozen_) k_.settle();
    const bool ok = kit::savePicture(k_.glass(), shots_ + "/" + a + ".png");
    if (onShot) onShot(a);
    return {ok, ok ? "" : "cannot write the picture"};
  }
  if (what == "expect") {                            // expect <key> <value> [<key> <value>]...
    while (in >> a >> b) {
      const int64_t wakes = d.wakesInMs() / 60000;
      const std::string is = a == "awake" ? std::to_string(d.awake()) : a == "starts" ? std::to_string(d.starts)
                           : a == "full" ? std::to_string(d.panel_.full) : a == "cold" ? std::to_string(d.panel_.partialOnCold)
                           : a == "wakes" ? std::to_string(wakes) : std::to_string(k_.value(a));
      if (is != ::script::number(a, b)) return {false, a + " is " + is + ", expected " + b};
    }
    return {};
  }
  if (what == "before") { before_ = marks(); return {}; }
  if (what == "nothing") {                           // since "before", nothing happened that a person or the card would notice
    in >> a;                                         // "nothing but sound": something is being played
    const Marks m = marks();
    std::string more;
    if (m.frames != before_.frames) more += " a picture";
    if (m.sounds != before_.sounds && a != "but") more += " a sound";
    if (m.light != before_.light) more += " the light";
    if (m.card != before_.card) more += " a write to the card";
    if (m.wifi != before_.wifi) more += " the radio";
    return {more.empty(), "no effect expected, but there was" + more};
  }
  if (what == "heard") {                             // heard <seconds>: at least so much sound since "before"
    double seconds = 0;
    in >> seconds;
    const double is = double(marks().sounds - before_.sounds) / 24000;
    return {is >= seconds, "only " + std::to_string(is) + " s of sound"};
  }
  if (what == "status") return {true, k_.ask("STATUS?"), true};
  if (what == "ask") { std::getline(in >> std::ws, a); return {true, k_.ask(a), true}; }
  if (what == "lines") {                             // the log holds this text
    std::getline(in >> std::ws, a);
    const bool found = std::any_of(d.lines.begin(), d.lines.end(), [&](const auto& l) { return l.find(a) != std::string::npos; });
    return {found, found ? "" : "no line with: " + a};
  }
  if (what == "battery") { d.millivolts = int(number(4000)); return {}; }
  if (what == "computer") { in >> a; d.computer = a == "on"; return {}; }
  if (what == "sound") { in >> a; d.audio_.source = a == "silence" ? sim::silence : sim::hum, d.audio_.failOutput = a == "broken"; return {}; }
  if (what == "failstore") { d.store_.cutAfter = int(number(0)); return {}; }   // power is about to fail at the n-th write of a setting
  if (what == "either") {                            // either <command> && <command> || <command> && ...
    std::getline(in, a);
    std::string why;
    for (size_t at = 0; at != std::string::npos;) {
      const size_t next = a.find("||", at);
      std::string all = a.substr(at, next == std::string::npos ? next : next - at);
      at = next == std::string::npos ? next : next + 2;
      Result r;
      for (size_t i = 0; r.ok && i != std::string::npos;) {
        const size_t end = all.find("&&", i);
        std::string one = all.substr(i, end == std::string::npos ? end : end - i);
        one.erase(one.find_last_not_of(' ') + 1);
        r = run(one);
        i = end == std::string::npos ? end : end + 2;
      }
      if (r.ok) return {};
      why += (why.empty() ? "" : " / ") + r.text;
    }
    return {false, why};
  }
  if (what == "panel") { in >> a; d.panel_.dead = a == "dead"; return {}; }
  if (what == "lower" || what == "upper") { d.press(what == "lower", number(60)); return {}; }   // the button itself
  if (what == "calls") {                             // calls none|some <host>: did the Recorder try to reach it?
    in >> a >> b;
    const auto all = d.net_.outgoing();
    const bool some = std::any_of(all.begin(), all.end(), [&](const auto& o) { return o.host == b; });
    return {some == (a == "some"), some ? "it called " + b : "it did not call " + b};
  }
  if (what == "holds" || what == "lost") {           // does the settings storage hold this text anywhere?
    std::getline(in >> std::ws, a);
    const bool some = std::any_of(d.store_.values.begin(), d.store_.values.end(), [&](const auto& v) { return v.second.find(a) != std::string::npos; });
    return {some == (what == "holds"), some ? "still stored: " + a : "not stored: " + a};
  }
  if (what == "quietlog") {                          // no line of the log may hold this text (spec 6.6)
    std::getline(in >> std::ws, a);
    const bool found = std::any_of(d.lines.begin(), d.lines.end(), [&](const auto& l) { return l.find(a) != std::string::npos; });
    return {!found, "the log holds: " + a};
  }
  if (what == "card") {
    in >> a;
    // Before the start: a full card, a recording that is gone or damaged, a card of a recorder that does not exist.
    const auto wav = [&] { char s[60]; std::snprintf(s, sizeof s, "/RECORDER/DATA/N00000/%08d.WAV", int(number(26))); return std::string(s); };
    if (a == "full") cardtest::occupy(d.card_.image, 100, 100);
    else if (a == "lose") return {cardtest::removeFile(d.card_.image, wav()), "no such recording"};
    else if (a == "damage") cardtest::damageFile(d.card_.image, wav(), 0);
    else if (a == "foreign") d.card_.image = sim::formatFat32(), cardtest::addFile(d.card_.image, "/voice/library.json", "{}"), cardtest::addFile(d.card_.image, "/voice/a.wav", "RIFF");
    else if (a == "locked") d.card_.readOnly = true;
    else if (a == "faulty") d.card_.writeErrors = true;
    else if (a == "slow") d.card_.accessUs = 500000;   // every access half a second
    else if (a == "fast") d.card_.accessUs = 500;
    else d.card_.present = a == "in", d.card_.readOnly = d.card_.writeErrors = false;
    return {};
  }
  if (what == "wifi") {
    in >> a;
    if (a == "add") {
      sim::AccessPoint p;
      in >> p.name >> p.password;
      p.joinMs = 1500, points_.push_back(p), d.wifi_.set(points_);
    } else if (a == "gone") {
      d.wifi_.set({}), d.wifi_.drop();
    } else {
      d.wifi_.set(points_);
    }
    return {};
  }
  if (what == "clock") {
    in >> a;
    if (a == "lost") d.loseClock(); else d.setUtc(std::atoll(a.c_str()));
    return {};
  }
  if (what == "server") {
    in >> a;
    const size_t colon = a.rfind(':');
    if (colon == std::string::npos) return {false, "server <host:port> <local port>"};
    d.net_.mapHost(a.substr(0, colon), std::atoi(a.c_str() + colon + 1), int(number(0)));
    return {};
  }
  if (what == "on") return {k_.on(), "no first picture"};
  if (what == "around") {                            // any of: wifi phone computer problem key yes
    bool phone = false, problem = false;
    for (std::string x; in >> x;) {
      if (x == "wifi") k_.network("Harbour", "invented-password");
      if (x == "wrong") k_.network("Harbour", "invented-password", true, "another-password");
      if (x == "silent") k_.network("Harbour", "invented-password", true, "", true);
      if (x == "far") k_.network("Harbour", "invented-password", false);
      if (x == "computer") d.computer = true;
      if (x == "key" || x == "problem") k_.key("sk-invented-0123456789abcdef");
      if (x == "problem" || x == "yes") k_.set([](model::Settings& s) { s.consent = model::Consent::Yes; });
      if (x == "no") k_.set([](model::Settings& s) { s.consent = model::Consent::No; });
      phone = phone || x == "phone", problem = problem || x == "problem";
    }
    if (!k_.on()) return {false, "no first picture"};
    if (phone && !k_.phone(true)) return {false, "the phone did not link"};
    k_.other(), d.run(700), k_.twice(false), d.run(700);    // away with the notice of the development build
    if (problem) d.run(25000);                       // exercise a warning that has already been present for a while
    return {k_.value("position") == -1, "not on Record"};
  }
  if (what == "online" || what == "radio") {
    // One of the stand-in servers of tools/capture.py, by its name: online 401, radio success, ...
    in >> a;
    std::string name = what + "_" + a;
    for (char& c : name) c = c == '-' ? '_' : char(std::toupper(c));
    const char* port = std::getenv(name.c_str());
    if (!port) return {false, "no server " + name + ": run this through tools/capture.py"};
    const std::string host = what == "online" ? "api.openai.com" : "st02.sslstream.dlf.de";   // the default station
    d.net_.mapHost(host, 443, std::atoi(port));
    if (what == "radio") d.net_.mapHost("node.test", 443, std::atoi(port));
    return {};
  }
  if (what == "phone") {                             // phone pair | phone send <name> <password> | phone gone
    in >> a;
    if (a == "gone") return {k_.phone(false), "the phone is still linked"};
    if (a == "pair") return {k_.phoneSends('P', "\x01"), "cannot pair"};
    if (a == "ask") {                                // a command of the note transfer
      std::getline(in >> std::ws, a);
      return {k_.phoneSends('C', "\xAE\x01") && k_.phoneSends('W', "\xAD" + a), "cannot ask"};
    }
    if (a == "freeze") return {k_.phoneSends('Z', "\x01"), "cannot freeze"};   // it takes no more packets
    in >> a >> b;
    return {k_.phoneSends('W', "\xAA" + a + "\n" + b), "cannot send"};
  }
  if (what == "lacking") { std::getline(in >> std::ws, d.lacking); return {}; }
  if (what == "air") {                               // air <name> <password> [silent]: in range, not saved
    sim::AccessPoint p;
    std::string x;
    in >> p.name >> p.password >> x;
    p.joinMs = 1500, p.silent = x == "silent", k_.air_.push_back(p), d.wifi_.set(k_.air_);
    return {};
  }
  if (what == "set") {                               // a setting, before the start
    in >> a >> b;
    k_.set([&](model::Settings& s) { s = model::Settings::unpack(s.pack() + a + "=" + b + "\n"); });
    return {};
  }
  if (what == "freeze") { frozen_ = true; return {}; }   // the next picture is taken now: the state would not last
  if (what == "lastpage") {                          // with a note focused on Home: opens it at its last page
    int n = 0;
    for (k_.select(), d.run(700); k_.value("place") == 2 && n < 60; n++) k_.select(), d.run(700);
    for (int i = 0; i < n; i++) k_.select(), d.run(700);
    return {k_.value("place") == 2, "the note did not open again"};
  }
  if (what == "times") {                             // times <n> <command>: with a pause that no double-tap spans
    const int64_t n = number(1);
    std::getline(in >> std::ws, a);
    for (int64_t i = 0; i < n; i++) {
      const Result r = run(a);
      if (!r.ok) return r;
      d.run(700);
    }
    return {};
  }
  if (what == "power") {
    in >> a, d.store_.cutAfter = -1;
    if (a == "on") d.powerOn(); else d.pullPower();
    return {};
  }
  if (what == "restart") { d.restartNow(); return {}; }
  if (what == "help") return {true, help(), true};
  return {false, "unknown command: " + what + " (try help)"};
}

}  // namespace script
