#include "tests/device/kit.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

#include "app/dev_board.h"
#include "app/selftest.h"
#include "core/image/png.h"
#include "core/model/insights_json.h"
#include "core/model/networks.h"
#include "core/power/battery.h"
#include "core/time/zone.h"

namespace kit {

namespace {
struct Seed { const char *title, *text; };
constexpr Seed kSeeds[] = {
    {"Lighthouse door", "We could paint the old lighthouse door green again and invite everybody from the harbour to a small picnic, with lemonade and music, before the season ends."},
    {"Bread oven", "A bread oven in the yard, built from the leftover bricks. Rye on Fridays, and anyone may bring their own dough."},
    {"", ""},
    {"Paper boats", "Fold one hundred paper boats and let them go at the upper bridge. The first one to reach the mill wins a jar of honey."},
    {"Garden plan", "Beans along the fence, pumpkins behind the shed, and a bench where the evening sun comes through the pear tree."},
    {"Night train", "A story that happens on one night train. Every chapter is a compartment, and the conductor is the only one who knows them all."},
    {"", "Just a loose thought without a title, about the sound the rain makes on the tin roof of the boat house."},
    {"Kite club", "Start a kite club for windy Sundays. Two kites, one long line, and a thermos of tea."},
};
void fill(platform::Board& b, const std::vector<NoteSpec>& notes, bool& done) {
  auto lib = services::makeLibrary(b);
  const auto fail = [](const char* what) { std::fprintf(stderr, "kit: %s\n", what); std::abort(); };
  if (lib->open() != services::CardState::Ready) fail("the invented card is not ready");
  std::vector<int16_t> sound(4096);
  for (auto it = notes.rbegin(); it != notes.rend(); ++it) {   // the newest is made last
    auto r = lib->record(it->age < 0 ? 0 : kNow - it->age);
    if (!r) fail("cannot record");
    uint64_t at = uint64_t(r->number()) * 77777;
    for (int64_t left = int64_t(it->seconds) * 16000; left > 0;) {
      const size_t n = size_t(std::min<int64_t>(left, int64_t(sound.size())));
      for (size_t i = 0; i < n; i++) sound[i] = sim::hum(at++);
      if (!r->append(sound.data(), n)) fail("cannot write sound");
      left -= int64_t(n);
    }
    model::Note n;
    n.samples = uint32_t(it->seconds) * 16000;
    for (int i = 0; i < model::kWaveBars; i++) n.wave[i] = uint8_t((i * 7 + int(r->number()) * 3) % 16 * (i % 5 ? 1 : 0));
    if (!r->finish({}, n)) fail("cannot finish");
    r.reset();
    if (!it->text.empty()) {
      if (!lib->writeText(n.number, services::Part::Text, it->text)) fail("cannot write text");
      if (it->insights) {
        model::Insights in;
        in.title = it->title, in.topic = "An invented topic", in.center = it->title, in.branches = {"Harbour", "Picnic", "Green door"};
        in.takeaways = {"Keep it small", "Ask the neighbours"};
        in.actions = model::Actions{"tasks", {{"Buy paint", "Green, one litre"}, {"Write the invitation", ""}}, {}, {}, {}, {}};
        in.actions->groceries = {{"Lemons", "six"}, {"Sugar", ""}}, in.actions->places = {{"The old lighthouse", "lighthouse"}};
        in.reflection = model::Reflection{"It sounds like a day you look forward to.", "Shared work makes a place yours.", "Who would you miss there?", "A small start is a start.", "", {"Pick a date"}, {}};
        if (!lib->writeText(n.number, services::Part::Insights, model::toJson(in))) fail("cannot write insights");
      }
    }
    if (!it->formatted.empty() && !lib->writeText(n.number, services::Part::Formatted, it->formatted)) fail("cannot write the formatted text");
    if (!lib->find(n.number, n)) fail("cannot find the note");
    n.title = it->title, n.preview = it->text.substr(0, 150);
    n.category = it->title.empty() ? "" : "Idea";
    n.text = it->text.empty() ? (it->state == model::TextState::Done ? model::TextState::None : it->state) : model::TextState::Done;
    n.formattedCost = it->formattedCost;
    if (!lib->update(n)) fail("cannot update the row");
  }
  // Nine days of battery readings, one an hour, with a charge three days ago.
  power::Battery battery;
  for (int h = 9 * 24; h > 0; h--) {
    const int since = h > 72 ? 9 * 24 - h : 72 - h;
    battery.update((h > 72 ? 4100 : 4180) - since * 3 - (h % 24 < 12 ? 6 : 0), false, int64_t(9 * 24 - h) * 3600 * 1000, kNow - int64_t(h) * 3600);
  }
  lib->saveBlob("battery", battery.pack());
  lib->close();
  done = true;
}
}  // namespace

model::Settings plain() {
  using namespace model;
  Settings s;
  s.size = Size::Medium, s.margin = Margin::Normal, s.navigation = Navigation::Top, s.orientation = Orientation::Portrait;
  s.ring = true, s.home = Home::List, s.volume = 80, s.theme = Theme::Pluck;
  return s;
}
void owner(model::Settings& s) {
  s.navigation = model::Navigation::Left, s.orientation = model::Orientation::Down, s.ring = false;
  s.home = model::Home::Hero, s.size = model::Size::Large, s.margin = model::Margin::None;
  s.capitals = true;                               // as the captures show it; the owner has since changed the default
}
gfx::Canvas Kit::glass() {
  std::string packed;
  gfx::Canvas out;
  std::lock_guard hold(d.panel_.m);
  const auto turn = d.store_.get("settings", packed) ? model::Settings::unpack(packed).orientation : model::Settings().orientation;
  gfx::Canvas c = d.panel_.glass;
  // Turning on by what is missing to a full circle.
  const int more = turn == model::Orientation::Down ? 1 : turn == model::Orientation::Landscape ? 2 : 0;
  if (turn == model::Orientation::Down) gfx::rotate(c, gfx::Turn::Half, out), c = out;
  if (more == 2) gfx::rotate(c, gfx::Turn::Half, out), c = out, gfx::rotate(c, gfx::Turn::Quarter, out), c = out;
  return c;
}

std::vector<NoteSpec> notes(int count) {
  std::vector<NoteSpec> v;
  for (int i = 0; i < count; i++) {
    const Seed& s = kSeeds[size_t(i) % std::size(kSeeds)];
    v.push_back({s.title, s.text, 12 + i * 31 % 200, int64_t(3000 + i * 50000), i % 8 == 0 || i % 8 == 3, model::TextState::Done});
  }
  return v;
}

std::vector<NoteSpec> library() {
  std::vector<NoteSpec> v = notes(26);
  const std::string text = kSeeds[0].text;
  v[0].seconds = 134, v[0].age = 40 * 60;
  for (const char* more : {" The harbour master said yes, as long as somebody brings the ladder back.", " Green was the colour of the first boat, so green it is.",
                           " We need two brushes, a rope and one afternoon without wind.", " The baker offered rolls, the school its long table.",
                           " If it rains, we meet in the boat house and tell each other stories instead.", " Somebody should write down who comes."})
    v[0].text += more;
  v[0].formatted = "Plan for the lighthouse\n\n- Paint the door green\n- Invite the harbour\n- Bring lemonade and music\n\nWhat we need\n\n- Two brushes\n- A rope\n- One afternoon without wind\n\nIf it rains, we meet in the boat house.";
  const auto day = [](int64_t days, int64_t seconds = 0) { return days * 86400 + seconds; };
  v[1].age = 3 * 3600, v[2].age = 6 * 3600;                                        // today
  v[3].age = day(1), v[4].age = day(1, 7200), v[5].age = day(3), v[6].age = day(4), v[7].age = day(6);
  v[8].age = day(20);
  v[9] = {"", "", 65, day(21), false, model::TextState::NoSpeech};
  v[10] = {"", "", 21, day(23), false, model::TextState::Failed};
  v[11] = {"", "", 17, -1};                                                        // made without a clock
  v[12].title = std::string(300, 'x');
  for (size_t i = 0; i < 300; i += 11) v[12].title.replace(i, std::min<size_t>(11, 300 - i), std::string("Lighthouse ").substr(0, std::min<size_t>(11, 300 - i)));
  v[13].title = "Donaudampfschifffahrtsgesellschaftskapitaen", v[13].text = "Donaudampfschifffahrtsgesellschaftskapitaenspatentpruefungskommission is one word.";
  v[14].title = "Rain \xF0\x9F\x8C\xA7 and \xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D", v[14].text = "Characters we do not have: \xE6\xBC\xA2 \xF0\x9F\x9B\xB6 e\xCC\x81 and a tab\there.";
  for (size_t i = 12; i < v.size(); i++) v[i].age = day(30 + int64_t(i) * 9);
  v[24].age = day(400), v[25].age = day(800);                                      // earlier years
  return v;
}

sim::Image card(const std::vector<NoteSpec>& notes, const sim::Format& format) {
  bool done = false;
  sim::Device d([&](platform::Board& b) { fill(b, notes, done); b.power().sleep(0); });
  d.audio_.keep = false;
  d.card_.image = sim::formatFat32(format);
  d.setUtc(kNow);
  d.powerOn();
  if (!d.until([&] { return done; }, 3600 * 1000, 1000)) std::fprintf(stderr, "kit: the invented card was not finished\n"), std::abort();
  d.run(100);
  return d.card_.image;
}

void Kit::Port::attach(std::function<std::string(std::string_view)> h) {
  handler = std::move(h);
  tasks->start("console", platform::Priority::Low, 4096, [this] {
    for (;;) {
      std::string line;
      bool terminal = false;
      {
        std::lock_guard hold(m);
        if (!in.empty()) line = in.front(), in.erase(in.begin());
        else if (!fromTerminal.empty()) line = fromTerminal.front(), fromTerminal.erase(fromTerminal.begin()), terminal = true;
      }
      if (line.empty()) { tasks->sleep(5); continue; }
      const std::string reply = handler(line);
      if (terminal) { toTerminal(reply); continue; }
      std::lock_guard hold(m);
      out.push_back(reply);
    }
  });
}

Kit::Kit(int count, const std::function<void(model::Settings&)>& settings, bool real) : Kit(notes(count), settings, real) {}
Kit::Kit(const std::vector<NoteSpec>& list, const std::function<void(model::Settings&)>& settings, bool real)
    : d([this](platform::Board& b) { 
        if (selftest) selftest::run(b, &port);
        auto dev = std::make_shared<app::DevBoard>(b, port);
        b.keep(dev);
        app::Options o = options;
        if (o.console) o.console = &dev->console();
        app::run(*dev, o);
      }, real) {
  options.console = &port;
  port.tasks = &d.tasks();
  if (!list.empty()) d.card_.image = card(list);
  d.setUtc(kNow);
  set(settings ? settings : [](model::Settings&) {});
}
void Kit::set(const std::function<void(model::Settings&)>& settings) {
  std::string old;
  model::Settings s = plain();
  if (d.store_.get("settings", old)) s = model::Settings::unpack(old);
  settings(s);
  d.store_.values["settings"] = s.pack();
  select_ = s.orientation == model::Orientation::Down;
}
Kit::~Kit() { if (phone_ >= 0) ::close(phone_); }

void Kit::network(const std::string& name, const std::string& password, bool inRange, const std::string& real, bool silent) {
  model::Networks n = model::Networks::unpack(d.store_.values["networks"]);
  n.put(name, password, true);
  d.store_.values["networks"] = n.pack();
  sim::AccessPoint p;
  p.name = name, p.password = real.empty() ? password : real, p.silent = silent, p.inRange = inRange, p.joinMs = 1200;
  air_.push_back(p), d.wifi_.set(air_);
}
void Kit::key(const std::string& key) {
  d.store_.values["key"] = key;
}
void Kit::zone() {
  timing::Zone z;
  z.name = "Europe/Berlin", z.shifts = {{kNow - 80 * 86400, 120}, {kNow + 130 * 86400, 60}};
  d.store_.values["zone"] = z.pack();
}
bool Kit::phone(bool here) {
  const auto wait = [&](int is) {
    for (int i = 0; i < 300; i++) {
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
      d.run(20);
      if (i % 5 == 4 && value("ble") == is) return true;
    }
    return false;
  };
  if (!here) {
    if (phone_ >= 0) ::close(phone_), phone_ = -1;
    return wait(0);
  }
  d.bluetooth_.remember("invented-phone");
  phone_ = ::socket(AF_INET, SOCK_STREAM, 0);
  sockaddr_in a{};
  a.sin_family = AF_INET, a.sin_port = htons(uint16_t(d.bluetooth_.port())), a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (::connect(phone_, reinterpret_cast<sockaddr*>(&a), sizeof a)) return false;
  const std::string id = "invented-phone", hello = std::string{'I', char(id.size()), '\0'} + id;
  return ::send(phone_, hello.data(), hello.size(), 0) == ssize_t(hello.size()) && wait(1);
}

bool Kit::phoneSends(char type, const std::string& rest) {
  const std::string frame = std::string{type, char(rest.size() & 255), char(rest.size() >> 8)} + rest;
  if (phone_ < 0) {                                  // a phone that was never paired
    phone_ = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET, a.sin_port = htons(uint16_t(d.bluetooth_.port())), a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::connect(phone_, reinterpret_cast<sockaddr*>(&a), sizeof a)) return false;
    phoneSends('I', "new-phone");
  }
  const bool sent = ::send(phone_, frame.data(), frame.size(), 0) == ssize_t(frame.size());
  for (int i = 0; i < 40; i++) std::this_thread::sleep_for(std::chrono::milliseconds(2)), d.run(10);
  return sent;
}

bool Kit::on(int64_t limitMs) {
  d.powerOn();
  const int before = d.panel_.count;
  return d.until([&] { return d.panel_.count > before; }, limitMs) && settle();
}
bool Kit::settle(int64_t limitMs) {
  int last = -1;
  const int64_t end = d.nowMs() + limitMs;
  while (d.nowMs() < end) {
    last = d.panel_.count;
    d.run(2600);                                     // longer than a full refresh and a double-tap together
    if (d.panel_.count == last) return true;
  }
  return false;
}
void Kit::twice(bool isSelect) {
  const bool lower = isSelect ? select_ : !select_;
  d.press(lower), d.run(80), d.press(lower);
}
void Kit::both(int64_t holdMs) {
  d.button(false, true), d.run(30), d.button(true, true);
  d.run(holdMs);
  d.button(false, false), d.run(20), d.button(true, false);
}
std::string Kit::ask(const std::string& line) {
  {
    std::lock_guard hold(port.m);
    port.out.clear(), port.in.push_back(line);
  }
  if (!d.until([&] { std::lock_guard hold(port.m); return !port.out.empty(); }, 12000)) return "no answer";
  std::lock_guard hold(port.m);
  return port.out.front();
}
int Kit::value(const std::string& name) {
  const std::string s = ask("STATUS?");
  const size_t at = s.find(" " + name + "=");
  return at == std::string::npos ? -999 : std::atoi(s.c_str() + at + name.size() + 2);
}
bool savePicture(const gfx::Canvas& c, const std::string& path) {
  const std::string png = image::png(c);
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  const bool ok = std::fwrite(png.data(), 1, png.size(), f) == png.size();
  return !std::fclose(f) && ok;
}

bool breakPart(sim::Device& d, const std::string& part) {
  if (part == "memory") d.memoryLimit = 3u << 20;
  else if (part == "screen") d.panel_.dead = true;
  else if (part == "buttons") d.lowerStuck = true;
  else if (part == "power") d.lacking = "deep sleep";
  else if (part == "battery") d.millivolts = 2100;
  else if (part == "clock") d.clockStands = true;
  else if (part == "card") d.card_.present = false;
  else if (part == "microphone") d.audio_.source = [](uint64_t) { return int16_t(0); };
  else if (part == "speaker") d.audio_.failOutput = true;
  else if (part == "wifi") d.wifi_.set({});
  else if (part == "bluetooth") d.bluetooth_.dead = true;
  else return false;
  return true;
}

}  // namespace kit
