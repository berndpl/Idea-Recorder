// What each press of the owner's benchmark costs, counted on the simulated board: bytes read before the picture,
// refreshes, and the time from the finger to the finished picture (docs/RUBRIC.md 9.1, P-B1 to P-B4).
//   budget [--out file.json] [--baseline .local/References/Performance/baseline.json]
// Card: 126 MB of invented audio in 10, 100 and 1000 notes, every access as slow as 1 MB/s and 0.5 ms. Sound is on, the
// saved network is out of reach, a key is saved. Each press starts from a freshly powered Recorder, so caches are cold.
#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>

#include "tests/device/kit.h"

namespace {
struct Press { const char* name; const char* view; int switches; bool select; int hold; int limit; };
// Routes and limits: .local/References/Performance/bench.py and the medians in docs/RUBRIC.md 9.1. The rows of Settings are
// one further down than there, because Style is the first.
const Press kPresses[] = {
    {"home_focus_newest", "record", 0, false, 60, 1108},   {"home_row_next", "record", 2, false, 60, 1137},
    {"home_page_next", "record", 8, false, 60, 1715},      {"open_settings", "record", 0, false, 700, 1161},
    {"note_open_visual", "record", 1, true, 60, 1283},     {"note_visual_to_text", "note", 0, true, 60, 811},
    {"note_page_turn", "notepage", 0, true, 60, 806},      {"note_open_actions", "notepage", 0, false, 60, 796},
    {"actions_next", "actions", 0, false, 60, 1041},       {"actions_back", "notepage", 1, true, 60, 797},
    {"note_go_home", "notepage", 0, false, 700, 1156},     {"details_open_reader", "details", 1, true, 60, 843},
    {"settings_row_next", "settings", 0, false, 60, 1127}, {"settings_open_battery", "settings", 6, true, 60, 1418},
    {"settings_open_storage", "settings", 7, true, 60, 6406}, {"settings_open_sleep", "settings", 8, true, 60, 804}};

struct Result { int64_t ms = -1, bytes = -1, all = -1; int refreshes = 0, full = 0; bool ok = false; };

Result measure(const Press& p, const sim::Image& image) {
  kit::Kit k(0, kit::owner);
  k.d.card_.image = image;
  k.d.card_.sectorUs = 512;                          // 1 MB/s
  k.zone(), k.key("sk-invented-0123456789abcdef"), k.network("Harbour", "invented-password", false);
  k.set([](model::Settings& s) { s.consent = model::Consent::Yes; });
  Result r;
  if (!k.on()) return r;
  k.d.run(28000);                                    // the words about the missing network have given way to the sign
  k.other(), k.d.run(3000);
  if (k.ask(std::string("VIEW ") + p.view).rfind("ERR", 0) == 0) return r;
  k.settle();
  for (int i = 0; i < p.switches; i++) k.other(), k.d.run(1500);
  k.settle();
  k.d.panel_.log.clear();
  const uint64_t before = k.d.card_.reads;
  const int64_t at = k.d.nowMs();
  const bool lower = k.lower(p.select);
  k.d.button(lower, true);
  uint64_t atStart = 0;
  bool up = false;
  for (int64_t end = at + 9000; k.d.nowMs() < end;) {
    k.d.run(1);
    if (!up && k.d.nowMs() >= at + p.hold) k.d.button(lower, false), up = true;
    if (!atStart && k.d.panel_.busy) atStart = k.d.card_.reads;
  }
  if (k.d.panel_.log.empty() || !atStart) return r;
  const sim::Shown& first = k.d.panel_.log.front();
  r.ms = first.endMs - at, r.bytes = int64_t(atStart - before) * 512, r.all = int64_t(k.d.card_.reads - before) * 512;
  r.refreshes = int(k.d.panel_.log.size());
  if (std::getenv("SHOW") && r.refreshes > 1) for (const auto& s : k.d.panel_.log) kit::savePicture(s.picture, std::string(std::getenv("SHOW")) + "/" + p.name + "-" + std::to_string(s.startMs - at) + ".png");
  for (const auto& s : k.d.panel_.log) r.full += s.kind == platform::Refresh::Full;
  r.ok = r.refreshes == 1 && r.bytes <= 64 * 1024 && r.ms <= p.limit + (r.full ? 1550 : 0);
  return r;
}

// Not presses: from a restart to Home (P-17), and the first byte of two answers over Wi-Fi (P-18, P-19). The start of the
// chip and of the real parts is no part of the simulation, so 1000 ms are added for them. That number is an
// assumption, not a measurement: the fixed waits in boards/waveshare_154/facts.h sum up to less than 0.2 s, and the rest
// is left for the boot loader, loading the program and the external memory. The first start on a board shows the truth.
struct Extra { const char* name; int limit; };
const Extra kExtras[] = {{"restart_to_home", 4695}, {"list_first_byte", 100}, {"list_first_byte_worst", 2590}, {"device_first_byte", 107}};
constexpr int64_t kStartOfTheParts = 1000;
Result extra(size_t which, const sim::Image& image) {
  kit::Kit k;
  k.d.card_.image = image, k.d.card_.sectorUs = 512;
  k.zone(), k.network("Harbour", "invented-password"), k.d.net_.mapListen(80, 0);
  Result r;
  if (which == 0) {
    const uint64_t before = k.d.card_.reads;
    const int64_t at = k.d.nowMs();
    if (!k.on()) return r;
    k.d.until([&] { return k.value("place") == 0 && !k.d.panel_.busy && !k.d.panel_.log.empty(); }, 9000, 1);
    k.settle();
    // The first picture that is Home: the ones before it are the logo or words such as "Reading notes".
    r.ms = k.d.panel_.log.back().endMs - at + kStartOfTheParts, r.refreshes = int(k.d.panel_.log.size()), r.bytes = r.all = int64_t(k.d.card_.reads - before) * 512;
    for (const auto& x : k.d.panel_.log) r.full += x.kind == platform::Refresh::Full;
    r.ok = r.ms <= kExtras[which].limit;
    return r;
  }
  if (!k.on() || !k.d.until([&] { return k.value("wifi") == 1; }, 60000, 500)) return r;
  k.d.run(3000);
  const std::string ask = std::string("GET ") + (which < 3 ? "/api/notes?offset=0&limit=50" : "/api/device") + " HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
  std::vector<int64_t> all;
  for (int turn = 0; turn < 10; turn++) {
    const int s = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET, a.sin_port = htons(uint16_t(k.d.net_.localPort(80))), a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (!a.sin_port || ::connect(s, reinterpret_cast<sockaddr*>(&a), sizeof a)) return ::close(s), r;
    const uint64_t before = k.d.card_.reads;
    ::send(s, ask.data(), ask.size(), 0), ::fcntl(s, F_SETFL, O_NONBLOCK);
    const int64_t at = k.d.nowMs();
    char part[4096];
    ssize_t n = -1;
    for (int i = 0; i < 9000 && n <= 0; i++) {
      n = ::recv(s, part, sizeof part, 0);
      if (n <= 0) k.d.run(1), usleep(200);             // the socket is real, the time is not
    }
    if (n <= 0 || std::string_view(part, 12) != "HTTP/1.1 200") return ::close(s), r;
    all.push_back(k.d.nowMs() - at), r.bytes = std::max(r.bytes, int64_t(k.d.card_.reads - before) * 512);
    for (int quiet = 0; n != 0 && quiet < 400;) if (n = ::recv(s, part, sizeof part, 0); n < 0) k.d.run(2), usleep(200), quiet++; else quiet = 0;
    ::close(s);
    k.d.run(300);
  }
  std::sort(all.begin(), all.end());
  r.ms = which == 2 ? all.back() : all[all.size() / 2];   // the median, or the first one after a change
  r.refreshes = 1, r.ok = r.ms <= kExtras[which].limit;
  return r;
}
constexpr size_t kAll = std::size(kPresses) + std::size(kExtras);
const char* nameOf(size_t i) { return i < std::size(kPresses) ? kPresses[i].name : kExtras[i - std::size(kPresses)].name; }
int limitOf(size_t i) { return i < std::size(kPresses) ? kPresses[i].limit : kExtras[i - std::size(kPresses)].limit; }
}  // namespace

int main(int argc, char** argv) {
  const char* out = argc == 3 && !std::strcmp(argv[1], "--out") ? argv[2] : nullptr;
  std::ostringstream json;
  json << "{\"simulated\": true, \"presses\": [";
  int bad = 0, fulls = 0, n = 0;
  std::vector<std::pair<pid_t, int>> jobs;
  const int sizes[] = {10, 100, 1000};
  for (const int notes : sizes) {
    int p[2];
    if (pipe(p)) return 3;
    const pid_t pid = fork();
    if (!pid) {
      auto list = kit::notes(notes);
      for (auto& x : list) x.seconds = std::max(2, 3938 / notes), x.insights = true;   // 126 MB in all
      list[0].text = kit::library()[0].text, list[0].formatted = kit::library()[0].formatted;
      const sim::Image image = kit::card(list);
      // One more process for each press: they do not depend on each other.
      std::vector<pid_t> kids;
      for (size_t i = 0; i < kAll; i++) {
        if (kids.size() >= 5) waitpid(kids.front(), nullptr, 0), kids.erase(kids.begin());
        const pid_t kid = fork();
        if (!kid) {
          const Result r = i < std::size(kPresses) ? measure(kPresses[i], image) : extra(i - std::size(kPresses), image);
          char line[200];
          const int len = std::snprintf(line, sizeof line, "%zu %lld %lld %lld %d %d %d\n", i, (long long)r.ms, (long long)r.bytes, (long long)r.all, r.refreshes, r.full, r.ok);
          if (write(p[1], line, size_t(len)) != len) _exit(1);
          _exit(0);
        }
        kids.push_back(kid);
      }
      for (const pid_t kid : kids) waitpid(kid, nullptr, 0);
      _exit(0);
    }
    close(p[1]), jobs.push_back({pid, p[0]});
  }
  std::printf("SIMULATED. ms from the finger to the finished picture; bytes read before it was drawn.\n%-24s %6s %8s %8s %8s\n", "press", "notes", "ms", "limit", "bytes");
  for (size_t j = 0; j < jobs.size(); j++) {
    FILE* f = fdopen(jobs[j].second, "r");
    std::map<size_t, Result> all;
    size_t i;
    long long ms, bytes, more;
    int refreshes, full, ok;
    while (std::fscanf(f, "%zu %lld %lld %lld %d %d %d", &i, &ms, &bytes, &more, &refreshes, &full, &ok) == 7) all[i] = {ms, bytes, more, refreshes, full, ok != 0};
    std::fclose(f), waitpid(jobs[j].first, nullptr, 0);
    for (i = 0; i < kAll; i++) {
      const Result r = all.count(i) ? all[i] : Result{};
      std::printf("%-24s %6d %8lld %8d %8lld  %d refresh%s%s %s\n", nameOf(i), sizes[j], (long long)r.ms, limitOf(i), (long long)r.bytes, r.refreshes, r.refreshes == 1 ? "" : "es", r.full ? " (full)" : "", r.ok ? "ok" : "FAIL");
      json << (n++ ? ",\n" : "\n") << "{\"press\": \"" << nameOf(i) << "\", \"notes\": " << sizes[j] << ", \"ms\": " << r.ms << ", \"limit\": " << limitOf(i)
           << ", \"bytes_before_drawing\": " << r.bytes << ", \"bytes_all\": " << r.all << ", \"refreshes\": " << r.refreshes << ", \"full\": " << r.full << ", \"ok\": " << (r.ok ? "true" : "false") << "}";
      bad += !r.ok, fulls += i < std::size(kPresses) ? r.full : 0;
    }
  }
  json << "\n], \"failed\": " << bad << ", \"full_refreshes\": " << fulls << "}\n";
  if (out) std::ofstream(out) << json.str();
  std::printf("%d measurements, %d failed, %d full refreshes after a press\n", n, bad, fulls);
  return bad != 0;
}
