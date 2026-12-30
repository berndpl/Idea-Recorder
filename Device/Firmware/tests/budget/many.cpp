// What grows with the number of notes: the start, presses far down the list, a new recording, the search for notes to
// process, the whole list for the Ideas app, a card that was changed on a computer, and Delete all.
//   many [notes...]      without numbers: 10 1000 3000 10000
// SIMULATED: card time is counted (1 MB/s and 0.5 ms an access, as in main.cpp), time for computing is not. Every note has
// 2 s of invented sound; each measurement has a freshly powered Recorder in a process of its own.
#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

#include "tests/device/kit.h"

namespace {
struct Cost { long long ms = -1, kb = -1; };
const char* const kNames[] = {"start to Home", "start, card was in a computer", "press right after the start", "newest note", "to the oldest note", "next row, far down",
                              "open the oldest note", "stop a recording", "delete a note", "start with search for work",
                              "start to the OpenAI question", "list for Ideas, first time", "list for Ideas, again", "list for Ideas, after a change", "Delete all",
                              "next row while Ideas reads", "newest note while Ideas reads", "start a recording while Ideas reads"};

void prepare(kit::Kit& k, const sim::Image& image, bool online) {
  k.d.card_.image = image, k.d.card_.sectorUs = 512;
  k.zone();
  k.network("Harbour", "invented-password", online);
}
struct Meter {
  kit::Kit& k;
  int64_t at;
  uint64_t reads;
  explicit Meter(kit::Kit& kit) : k(kit), at(kit.d.nowMs()), reads(kit.d.card_.reads) {}
  Cost now() const { return {k.d.nowMs() - at, (long long)(k.d.card_.reads - reads) / 2}; }
};
// From the finger to the end of the first new picture; the card is counted until things are quiet.
Cost press(kit::Kit& k, const std::function<void()>& act) {
  k.d.panel_.log.clear();
  const Meter m(k);
  act();
  if (!k.d.until([&] { return !k.d.panel_.log.empty() && !k.d.panel_.busy; }, 120000, 1)) return {};
  const Cost c{k.d.panel_.log.front().endMs - m.at, m.now().kb};
  k.settle();
  return c;
}
// Everything Ideas asks for in one pass: pages of 50, one after the other.
Cost list(kit::Kit& k, int notes, const std::function<void(int64_t)>& meanwhile = {}) {
  const Meter m(k);
  long long busy = 0;
  for (int from = 0; from < notes; from += 50) {
    const int s = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET, a.sin_port = htons(uint16_t(k.d.net_.localPort(80))), a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (!a.sin_port || ::connect(s, reinterpret_cast<sockaddr*>(&a), sizeof a)) return ::close(s), Cost{};
    const std::string ask = "GET /api/notes?offset=" + std::to_string(from) + "&limit=50 HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
    ::send(s, ask.data(), ask.size(), 0), ::fcntl(s, F_SETFL, O_NONBLOCK);
    std::string all;
    char part[16384];
    const int64_t began = k.d.nowMs();
    int64_t last = began;
    for (int idle = 0; idle < 60000;) {
      const ssize_t n = ::recv(s, part, sizeof part, 0);
      if (n > 0) { all.append(part, size_t(n)), last = k.d.nowMs(), idle = 0; continue; }
      if (n == 0) break;
      if (meanwhile) meanwhile(k.d.nowMs() - m.at);
      k.d.run(1), idle++, usleep(50);                  // the socket is real, the time is not
    }
    ::close(s);
    if (all.rfind("HTTP/1.1 200", 0)) return {};
    busy += last - began;
  }
  return {busy, m.now().kb};
}

Cost measure(int what, int notes, const sim::Image& given) {
  sim::Image image = given;
  const bool wifi = (what >= 11 && what <= 13) || what > 14;
  if (what == 1) {                                     // any other value where the Recorder left its own mark
    for (uint32_t s = 0; s < 70000; s++) {
      sim::Sector x;
      std::memcpy(x.data(), image.at(s), x.size());
      if (std::memcmp(x.data(), "RRaA", 4)) continue;
      for (size_t i = 4; i < 484; i++) x[i] = 0;
      image.set(s, x.data());
    }
  }
  kit::Kit k(0, kit::owner);
  prepare(k, image, wifi);
  if (what == 9 || what == 10) k.key("sk-invented-0123456789abcdef");
  k.set([&](model::Settings& s) { s.consent = what == 9 ? model::Consent::Yes : model::Consent::Unasked; });
  if (what <= 2) {
    const Meter m(k);
    k.d.powerOn();
    if (!k.d.until([&] { return k.value("place") == 0 && k.value("notes") == notes && !k.d.panel_.busy && !k.d.panel_.log.empty(); }, 600000, 1)) return {};
    if (what < 2) { k.settle(); return {k.d.panel_.log.back().endMs - m.at + 1000, m.now().kb}; }   // 1000: see main.cpp
    return press(k, [&] { k.other(); });
  }
  if (what == 9 || what == 10) {
    const Meter m(k);
    k.d.powerOn();
    if (what == 10) {                                  // it comes by itself, 2 s after the start
      if (!k.d.until([&] { return k.value("place") == 11 /* Place::Ask */ && !k.d.panel_.busy; }, 600000, 1)) return {};
      return {k.d.panel_.log.back().endMs - m.at, m.now().kb};
    }
    uint64_t before = 0;                               // nothing is pressed: until the card has been quiet for 1 s
    int64_t last = m.at;
    while (k.d.nowMs() - last < 1000 || k.d.nowMs() - m.at < 6000) { k.d.run(10); if (k.d.card_.reads != before) before = k.d.card_.reads, last = k.d.nowMs(); }
    return {last - m.at, m.now().kb};
  }
  if (!k.on(600000)) return {};
  if (wifi) {
    if (!k.d.until([&] { return k.value("wifi") == 1; }, 60000, 500)) return {};
    k.d.run(3000);
    if (what > 14) {                                   // the slowest of ten presses, all while the list is being read
      long long worst = -1;
      int64_t began = -1, next = 200;
      int presses = 0;
      bool up = true;
      if (what == 16) k.other(), k.settle();
      list(k, notes, [&](int64_t t) {
        if (began < 0 && t >= next && presses < 10) k.d.panel_.log.clear(), began = k.d.nowMs(), up = false, k.d.button(k.lower(what != 15), true);
        if (!up && k.d.nowMs() - began >= 60) k.d.button(k.lower(what != 15), false), up = true;
        if (began >= 0 && up && !k.d.panel_.log.empty() && !k.d.panel_.busy) {
          worst = std::max<long long>(worst, k.d.panel_.log.front().endMs - began), began = -1, next = t + 1500;
          presses = what == 15 ? presses + 1 : 10;     // the others lead away from Home: once
        }
      });
      return {worst, 0};
    }
    Cost c = list(k, notes);
    if (what == 11) return c;
    k.d.run(1000);
    if (what == 13) { k.select(), k.d.run(4000), k.select(), k.settle(); notes++; }
    return list(k, notes);
  }
  k.d.run(28000), k.settle();
  switch (what) {
    case 3: k.other(), k.settle(); return press(k, [&] { k.select(); });
    case 4: return press(k, [&] { k.twice(false); });
    case 5: k.twice(false), k.settle(); k.twice(false), k.settle(); k.twice(false), k.settle(); return press(k, [&] { k.other(); });
    case 6: k.twice(false), k.settle(); return press(k, [&] { k.select(); });
    case 7: k.select(), k.d.run(5000); return press(k, [&] { k.select(); });
    default: break;
  }
  return {};
}

// The library alone, for what takes many presses.
Cost direct(int what, const sim::Image& image) {
  Cost c;
  bool done = false;
  sim::Device* self = nullptr;
  sim::Device d([&](platform::Board& b) {
    auto lib = services::makeLibrary(b);
    if (lib->open() == services::CardState::Ready) {
      const int64_t at = b.clock().ms();
      const uint64_t before = self->card_.reads;
      std::vector<model::Note> newest;
      lib->list(0, 1, newest);
      const auto r = what == 8 ? lib->remove(newest[0].number) : lib->removeAll();
      if (r == services::Removal::Done) c = {b.clock().ms() - at, (long long)(self->card_.reads - before) / 2};
    }
    done = true;
    b.power().sleep(0);
  });
  self = &d;
  d.card_.image = image, d.card_.sectorUs = 512, d.setUtc(kit::kNow);
  d.powerOn();
  d.until([&] { return done; }, 7200 * 1000, 10);
  return c;
}
}  // namespace

int main(int argc, char** argv) {
  std::vector<int> sizes;
  for (int i = 1; i < argc; i++) sizes.push_back(std::atoi(argv[i]));
  if (sizes.empty()) sizes = {10, 1000, 3000, 10000};
  constexpr int kAll = int(std::size(kNames));
  int p[2];
  if (pipe(p)) return 3;
  for (const int notes : sizes) if (!fork()) {
    auto specs = kit::notes(notes);
    // All of them are finished, as most are on a full card. So the search for work has to look at every one.
    for (auto& x : specs) x.seconds = 2, x.insights = true, x.text = x.text.empty() ? "An invented thought about the garden wall." : x.text, x.formatted = "- " + x.text;
    const sim::Image image = kit::card(specs);
    int running = 0;
    for (int i = 0; i < kAll; i++) {
      if (running == 4) wait(nullptr), running--;
      if (!fork()) {
        const Cost c = i == 8 || i == 14 ? direct(i, image) : measure(i, notes, image);
        char line[80];
        const int len = std::snprintf(line, sizeof line, "%d %d %lld %lld\n", i, notes, c.ms, c.kb);
        _exit(write(p[1], line, size_t(len)) != len);
      }
      running++;
    }
    while (wait(nullptr) > 0) {}
    _exit(0);
  }
  close(p[1]);
  std::map<int, std::map<int, Cost>> all;
  FILE* f = fdopen(p[0], "r");
  int i, n;
  long long ms, kb;
  while (std::fscanf(f, "%d %d %lld %lld", &i, &n, &ms, &kb) == 4) all[i][n] = {ms, kb};
  std::printf("SIMULATED. ms / KB read from the card\n%-32s", "notes");
  for (const int s : sizes) std::printf("%18d", s);
  for (i = 0; i < kAll; i++) {
    std::printf("\n%-32s", kNames[i]);
    for (const int s : sizes) std::printf("%9lld /%7lld", all[i][s].ms, all[i][s].kb);
  }
  std::printf("\n");
}
