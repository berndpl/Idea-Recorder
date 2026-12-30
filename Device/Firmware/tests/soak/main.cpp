// Long use of the whole simulated Recorder (S5-09, S5-10): soak sleep|awake. Started by tools/soak.py, which runs the
// stand-in servers. "sleep" is seven days with a restart a day and all the sleeping; "awake" is 24 hours that never sleep, because sleep
// restarts the program and would hide a leak.
#include <arpa/inet.h>
#include <execinfo.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <thread>
#include <vector>

#include "boards/sim/world.h"
#include "tests/device/kit.h"
#include "tests/support/card_check.h"

// ---- Memory of the firmware's tasks only: not of this program and not of the simulated card. ----
namespace {
std::atomic<long long> live{0}, whileListening{0};
std::atomic<int> ofSize[4096];                       // pieces in use of each size, to find what grew
std::thread::id self;
sim::Card* theCard = nullptr;
struct Head { size_t bytes; uint64_t counted; void* from[14]; };
std::atomic<Head*> large[256];                       // pieces from 4096 bytes on, to name the one that grew
void note(Head* was, Head* is) {
  for (auto& slot : large) if (Head* h = was; slot.compare_exchange_strong(h, is)) return;
}
void* take(size_t n) {
  auto* h = static_cast<Head*>(std::malloc(n + sizeof(Head)));
  if (!h) std::abort();
  h->bytes = n, h->counted = self != std::thread::id() && std::this_thread::get_id() != self && !sim::aside && !(theCard && theCard->busy);
  if (h->counted) live += static_cast<long long>(n), whileListening += sim::listening, ofSize[n < 4096 ? n : 4095]++;
  if (h->counted && n >= 4096) std::memset(h->from, 0, sizeof h->from), ::backtrace(h->from, 14), note(nullptr, h);
  return h + 1;
}
void give(void* p) {
  if (!p) return;
  Head* h = static_cast<Head*>(p) - 1;
  if (h->counted) live -= static_cast<long long>(h->bytes), ofSize[h->bytes < 4096 ? h->bytes : 4095]--;
  if (h->counted && h->bytes >= 4096) note(h, nullptr);
  std::free(h);
}
}  // namespace
void* operator new(size_t n) { return take(n); }
void* operator new[](size_t n) { return take(n); }
void* operator new(size_t n, const std::nothrow_t&) noexcept { return take(n); }
void* operator new[](size_t n, const std::nothrow_t&) noexcept { return take(n); }
void operator delete(void* p) noexcept { give(p); }
void operator delete[](void* p) noexcept { give(p); }
void operator delete(void* p, size_t) noexcept { give(p); }
void operator delete[](void* p, size_t) noexcept { give(p); }
void operator delete(void* p, const std::nothrow_t&) noexcept { give(p); }
void operator delete[](void* p, const std::nothrow_t&) noexcept { give(p); }

namespace {
int bad = 0;
void need(bool ok, const std::string& what) {
  if (!ok) bad++, std::printf("FAIL %s\n", what.c_str()), std::fflush(stdout);
}
int port(const char* name) { const char* p = std::getenv(name); return p ? std::atoi(p) : 0; }

// The usual library in front of simple notes: from the first day on every number has three digits, so texts that are kept
// in memory have the same length at every checkpoint.
constexpr int kNotes = 110;
std::vector<kit::NoteSpec> hundred() {
  auto all = kit::library();
  const auto more = kit::notes(kNotes - int(all.size()));
  all.insert(all.end(), more.begin(), more.end());
  return all;
}

struct Use {
  kit::Kit k{hundred(), [](model::Settings& s) { s.consent = model::Consent::Yes; }};
  const bool sleeps;
  uint32_t random = 7;
  int recorded = 0, played = 0, removed = 0, turned = 0, rested = 0, synced = 0, restarted = 0;

  explicit Use(bool sleep) : sleeps(sleep) {
    k.d.audio_.keep = k.d.panel_.keep = false;
    k.zone(), k.key("sk-invented-0123456789abcdef"), k.network("Harbour", "invented-password");
    k.d.net_.mapHost("api.openai.com", 443, port("ONLINE_MIXED"));
    k.d.net_.mapListen(80, 0);
    if (!sleep) k.options.awakeAtLeast = INT64_MAX / 4;
    theCard = &k.d.card_, self = std::this_thread::get_id();
    need(k.on(), "did not start");
  }
  int next(int below) { return random = random * 1664525 + 1013904223, int(random >> 8) % below; }
  void home() {
    if (!k.d.awake()) {
      k.d.press(true), k.d.until([&] { return k.d.awake(); }, 5000), k.d.run(3000);
    }
    for (int i = 0; i < 8 && !(k.value("place") == 0 && k.value("position") == -1); i++) k.d.run(700), k.value("place") == 11 ? k.select() : k.other(700), k.d.run(900);
    if (k.value("place") == 7) k.other(700), k.d.run(900);
    need(k.value("place") == 0 && k.value("position") == -1, "cannot reach Home, place " + std::to_string(k.value("place")));
  }
  void record(int seconds) {
    home();
    const int before = k.value("notes");
    if (next(2)) {
      k.select(), k.d.run(seconds * 1000), k.select();
    } else {
      const bool lower = k.lower(true);
      k.d.button(lower, true), k.d.run(1000);
      k.other(), k.d.run(seconds * 1000), k.d.button(lower, false);
    }
    k.d.until([&] { return k.value("recording") == 0; }, 20000, 100), k.d.run(1500);
    need(k.value("notes") == before + 1, "a recording is missing");
    recorded++;
  }
  void open(int down) {                              // the menu of a note, focus on its first row
    home();
    for (int i = 0; i < down; i++) k.other(), k.d.run(700);
    k.select(), k.d.run(900);
    if (k.value("place") == 2) k.other(), k.d.run(700);
    for (int i = 0; i < 8 && k.value("focus") != 0; i++) k.other(), k.d.run(700);
    need(k.value("place") == 3, "no note menu");
  }
  void play() {
    open(1 + next(4));
    k.other(), k.d.run(700), k.select(), k.d.run(2500);
    need(k.value("place") == 4, "does not play");
    k.select(), k.d.run(1200);
    need(k.value("place") == 3, "does not stop");
    played++;
  }
  void remove() {
    const int before = k.value("notes");
    open(1 + next(3));
    k.twice(false), k.d.run(700), k.select(), k.d.run(9000);
    need(k.value("notes") == before - 1, "a note was not deleted");
    removed++;
  }
  void turn(int pages) {
    home();
    k.twice(false), k.d.run(700);                    // the oldest notes have texts
    for (int i = 0; i < pages; i++) k.select(), k.d.run(650);
    turned += pages;
  }
  void rest() {
    if (!sleeps) return k.d.run(390000);             // seven rounds make more than 24 hours
    need(k.d.until([&] { return k.d.asleep(); }, 900000, 500), "does not sleep, place " + std::to_string(k.value("place")));
    rested++;
  }
  // What the Ideas app does on its rounds: the list, then a text and a recording.
  std::string get(const std::string& path) {
    const int s = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET, a.sin_port = htons(uint16_t(k.d.net_.localPort(80))), a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    std::string all;
    if (!a.sin_port || ::connect(s, reinterpret_cast<sockaddr*>(&a), sizeof a)) return ::close(s), all;
    const std::string ask = "GET " + path + " HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
    ::send(s, ask.data(), ask.size(), 0);
    ::fcntl(s, F_SETFL, O_NONBLOCK);
    char part[16384];
    for (int quiet = 0; quiet < 4000;) {
      const ssize_t n = ::recv(s, part, sizeof part, 0);
      if (n > 0) { all.append(part, size_t(n)), quiet = 0; continue; }
      if (n == 0) break;
      k.d.run(5), quiet++;
      if (quiet % 10 == 9) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ::close(s);
    return all;
  }
  void sync() {
    home();
    if (!k.d.until([&] { return k.value("wifi") == 1; }, 60000, 500)) return need(false, "no network");
    const std::string list = get("/api/notes");
    need(list.find("200") == 9, "no list: " + list.substr(0, 160) + " port " + std::to_string(k.d.net_.localPort(80)));
    const size_t at = list.find("\"num\":");
    if (at != std::string::npos) {
      const std::string n = std::to_string(std::atoi(list.c_str() + at + 6));
      need(get("/wav?num=" + n).find("RIFF") != std::string::npos, "no recording from the server");
    }
    get("/api/device"), get("/api/screenshots");
    synced++;
  }
  void day(int number) {
    const int64_t begun = k.d.nowMs();
    for (int i = 0; i < 30; i++) {
      if (i % 3 == 0) record(i == 3 ? 600 : 3 + next(i == 6 ? 200 : 25));
      if (i % 3 != 1) play();
      if (i % 3 == 2) remove();
      turn(5);
      if (i % 10 == 5) sync();
      if (i % 10 == 7) home(), k.both(300), k.d.run(3000);
      if (i == 20 && sleeps) k.d.restartNow(), k.d.run(6000), restarted++;
      rest();
    }
    if (sleeps) k.d.run(std::max<int64_t>(0, begun + 86400000 - k.d.nowMs()));   // the night, with its timer wakes
    else k.d.run(600000);
    std::printf("day %d done: %d notes\n", number, notes), std::fflush(stdout);
  }
  int notes = 0;
};
}  // namespace

int main(int argc, char** argv) {
  const bool sleep = argc == 2 && !std::strcmp(argv[1], "sleep");
  if (argc != 2 || (!sleep && std::strcmp(argv[1], "awake"))) return std::fprintf(stderr, "soak sleep|awake\n"), 2;
  Use u(sleep);
  long long first = 0, most = 0;
  size_t files = 0;
  sim::Image last;
  cardtest::Report before;
  for (int day = 1; day <= 7; day++) {
    u.day(day);
    u.home();
    u.k.d.until([&] { return u.k.value("online") == 0; }, 240000, 1000);
    u.k.d.run(20000);
    u.notes = u.k.value("notes");
    need(u.notes == kNotes, std::to_string(kNotes) + " notes expected, found " + std::to_string(u.notes));
    // Equal checkpoints: Home on its last page. Its notes never change here, while the newest ones have other texts each
    // day, and the texts on the screen are in memory.
    u.k.twice(false), u.k.d.run(5000);
    u.k.d.lines.clear(), u.k.d.lit.clear();
    const long long now = live;
    static int then[4096];
    if (day > 2 && now != first) for (size_t i = 0; i < std::size(then); i++) if (ofSize[i] != then[i]) std::printf("  %d more pieces of %zu bytes than on day 2\n", ofSize[i] - then[i], i);
    if (day == 2) for (size_t i = 0; i < std::size(then); i++) then[i] = ofSize[i];
    std::vector<Head*> pieces;
    for (auto& slot : large) if (Head* h = slot) pieces.push_back(h);
    std::sort(pieces.begin(), pieces.end(), [](const Head* a, const Head* b) { return a->bytes < b->bytes; });
    std::printf("  large pieces:");
    for (const Head* h : pieces) std::printf(" %zu", h->bytes);
    std::printf("\n");
    if (day > 2 && now != first) for (Head* h : pieces) {   // who asked for them
      std::printf("  %zu bytes from\n", h->bytes), std::fflush(stdout);
      ::backtrace_symbols_fd(h->from, 14, 1);
    }
    // The card, read without any code of the firmware.
    const cardtest::Report r = cardtest::examine(u.k.d.card_.image);
    for (const auto& e : r.errors) need(false, "card: " + e);
    need(!r.lost, std::to_string(r.lost) + " lost clusters");
    size_t recordings = 0, trash = 0;
    for (const auto& [path, f] : r.files) {
      if (path.find("/TRASH/") != path.npos) trash++;
      if (!path.ends_with(".WAV")) continue;
      recordings++;
      const auto old = before.files.find(path);
      if (old != before.files.end()) need(cardtest::sameFile(last, old->second, u.k.d.card_.image, f), "a recording changed: " + path);
    }
    need(recordings == size_t(u.notes), std::to_string(recordings) + " recordings on the card");
    need(trash <= 1, std::to_string(trash) + " leftovers in the trash folder");
    std::printf("SIMULATED day %d: %zu files, %lld bytes in use by the firmware's tasks\n", day, r.files.size(), now);
    if (day == 2) first = now, files = r.files.size();
    most = std::max(most, now);
    if (day == 7) need(now == first, "memory differs from day 2 by " + std::to_string(now - first) + " bytes"), need(r.files.size() < files + 60, "files pile up");
    last = u.k.d.card_.image, before = r;
  }
  need(!whileListening, std::to_string(whileListening) + " allocations by the task that has the microphone open");
  if (!sleep) need(u.k.d.starts == 1, "an unplanned restart"), need(u.k.d.nowMs() >= 86400000, "shorter than 24 hours");
  std::printf("%d recordings, %d plays, %d deletions, %d page turns, %d sleeps, %d syncs, %d restarts, %d starts, %.1f days: %d failed\n", u.recorded,
              u.played, u.removed, u.turned, u.rested, u.synced, u.restarted, u.k.d.starts, double(u.k.d.nowMs()) / 86400000, bad);
  self = {};
  return bad != 0;
}
