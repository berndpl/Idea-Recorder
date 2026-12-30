// Runs the online services over real sockets against run.py and prints what became of the notes as JSON.
//   online_driver provider <port> <seconds> <minutes of simulated time> [relentless]
//   online_driver radio <port>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

#include "core/json/view.h"
#include "core/online/models.h"
#include "core/radio/stations.h"
#include "services/online.h"
#include "services/radio.h"
#include "tests/support/online_board.h"
#include "tests/support/online_library.h"
#include "tests/support/online_net.h"

namespace {
using json::quote;

// Real time runs `speed` times as fast, and pauses between rounds of work are skipped.
struct FastClock : standin::Clock {
  int speed = 1;
  std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
  int64_t real() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count() * speed; }
  int64_t ms() override { return now + real(); }
  bool utc(int64_t& s) override { return s = base + ms() / 1000, true; }
};
struct Board : standin::Board {
  FastClock fast;
  standin::SocketNet sockets;
  Board() { useNet(sockets); }
  platform::Clock& clock() override { return fast; }
};

uint32_t crc(services::Reader& r) {               // the same sum as zlib.crc32
  static uint32_t table[256];
  if (!table[1]) for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ c >> 1 : c >> 1; table[i] = c; }
  uint32_t c = 0xFFFFFFFF;
  std::vector<uint8_t> b(1 << 16);
  r.seek(44);
  for (int n; (n = r.read(b.data(), b.size())) > 0;) for (int i = 0; i < n; i++) c = table[(c ^ b[size_t(i)]) & 255] ^ c >> 8;
  return ~c;
}

struct Host : services::OnlineHost {
  std::string events;
  model::Consent consent() override { return model::Consent::Yes; }
  std::string apiKey() override { return "sk-invented-for-tests"; }
  model::Language language() override { return model::Language::English; }
  std::string perspective() override { return "pressure-test"; }
  bool joined() override { return true; }
  bool connect() override { return true; }
  bool allowed() override { return true; }
  int64_t idleMs() override { return 1'000'000; }
  void event(const services::OnlineEvent& e) override {
    static const char* const kinds[] = {"connecting", "transcribing", "ready", "nospeech", "summarizing", "finished", "failed", "keychecked"};
    static const char* const problems[] = {"", "offline", "busy", "key", "credit", "model", "refused", "broken", "cancelled", "unreadable", "notstored"};
    events += (events.empty() ? "\"" : ",\"") + std::string(kinds[e.kind]) + (e.part ? " " + std::to_string(e.part) + "/" + std::to_string(e.parts) : "") +
              (e.problem != online::Problem::None ? std::string(" ") + problems[int(e.problem)] : "") + "\"";
  }
};

int provider(Board& b, int port, uint32_t seconds, int64_t minutes, bool relentless) {
  b.fast.speed = b.sockets.speed = 40;
  b.sockets.routes[online::kProviderHost] = {port, true};
  standin::Library library;
  library.add(1, seconds, relentless ? standin::Sound::Relentless : standin::Sound::Speech);
  Host host;
  services::Online worker(b, library, host);
  worker.recorded(1);
  const uint32_t before = crc(*library.read(1, services::Part::Audio));
  for (const int64_t end = b.fast.ms() + minutes * 60'000; b.fast.ms() < end;) {
    const int64_t wait = worker.step();
    if (library.notes[1].text != model::TextState::Waiting && !library.notes[1].retryAt && !host.events.empty() && !worker.wantsAwake() && wait >= 60'000) break;
    if (wait > 100) b.fast.now += wait;
  }
  const model::Note& n = library.notes[1];
  static const char* const states[] = {"none", "waiting", "running", "done", "nospeech", "failed"};
  std::string journal;
  for (const auto& j : library.journal) if (!j.starts_with("row")) journal += (journal.empty() ? "\"" : ",\"") + j + "\"";
  std::printf("{\"state\":\"%s\",\"attempts\":%d,\"text\":%s,\"insights\":%s,\"formatted\":%s,\"stored\":[%s],\"events\":[%s],\"crc\":%u,\"audioUnchanged\":%s}\n", states[int(n.text)], int(n.attempts),
              quote(library.text(1)).c_str(), n.insights ? library.text(1, services::Part::Insights).c_str() : "null", quote(library.text(1, services::Part::Formatted)).c_str(), journal.c_str(),
              host.events.c_str(), before, crc(*library.read(1, services::Part::Audio)) == before ? "true" : "false");
  return 0;
}

struct Listener : services::RadioHost {
  std::string states, title;
  services::RadioState last = services::RadioState::Stopped;
  void radio(services::RadioState s, const std::string& t) override {
    if (s != last || states.empty()) states += (states.empty() ? "" : ",") + std::to_string(int(s));
    last = s, title = t;
  }
  bool cueing() override { return false; }
  void mix(int16_t*, size_t) override {}
};
int radioTest(Board& b, int port) {
  net::Url u;
  net::parseUrl(radio::kStation[1].url, u);
  b.sockets.routes[u.host] = b.sockets.routes["node.test"] = {port, u.encrypted};
  Listener l;
  services::Radio r(b, l);
  r.play(1);
  std::string url;
  while (r.next(url)) r.run(url);
  std::printf("{\"states\":[%s],\"title\":%s,\"seconds\":%.2f}\n", l.states.c_str(), quote(l.title).c_str(), double(b.sound.heard.size()) / 24000);
  return 0;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  Board b;
  const std::string what = argv[1];
  const int port = std::atoi(argv[2]);
  if (what == "provider" && argc >= 5) return provider(b, port, uint32_t(std::atoi(argv[3])), std::atoi(argv[4]), argc > 5);
  if (what == "radio") return radioTest(b, port);
  return 2;
}
