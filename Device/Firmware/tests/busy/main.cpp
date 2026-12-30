// The whole device on real threads and in real time, with everything at once: a recording whose samples can be told
// apart, a card that stops for 500 ms again and again, partial and full refreshes, the app downloading recordings, and a
// transcription that was just being sent. Built with the race checker (tools/validate.py busy), where a data race ends
// the program, and usable in every other build. Exit code 0: every sample there, no press lost, no race.
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <cstdio>
#include <thread>

#include "tests/device/kit.h"
#include "tests/support/card_check.h"

namespace {
int bad = 0;
void need(bool ok, const std::string& what) { if (!ok) bad++, std::printf("FAIL %s\n", what.c_str()), std::fflush(stdout); }

int dial(int port) {
  const int s = ::socket(AF_INET, SOCK_STREAM, 0);
  sockaddr_in a{};
  a.sin_family = AF_INET, a.sin_port = htons(uint16_t(port)), a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (::connect(s, reinterpret_cast<sockaddr*>(&a), sizeof a)) return ::close(s), -1;
  const timeval limit{5, 0};
  ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
  return s;
}
int64_t get(int port, const std::string& path) {
  const int s = dial(port);
  if (s < 0) return 0;
  const std::string ask = "GET " + path + " HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
  ::send(s, ask.data(), ask.size(), 0);
  char part[16384];
  int64_t all = 0;
  for (ssize_t n; (n = ::recv(s, part, sizeof part, 0)) > 0;) all += n;
  return ::close(s), all;
}
}  // namespace

int main(int argc, char** argv) {
  const int seconds = argc > 1 ? std::atoi(argv[1]) : 8, rounds = argc > 2 ? std::atoi(argv[2]) : 3;
  // A stand-in for the provider: takes what is sent, slowly, and never answers.
  const int provider = ::socket(AF_INET, SOCK_STREAM, 0);
  sockaddr_in a{};
  a.sin_family = AF_INET, a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  socklen_t size = sizeof a;
  ::bind(provider, reinterpret_cast<sockaddr*>(&a), sizeof a), ::listen(provider, 8), ::getsockname(provider, reinterpret_cast<sockaddr*>(&a), &size);
  std::atomic<bool> stop{false};
  std::atomic<int64_t> uploaded{0}, downloaded{0};
  std::thread upstream([&] {
    while (!stop) {
      const int s = ::accept(provider, nullptr, nullptr);
      if (s < 0) break;
      char part[2048];
      for (ssize_t n; !stop && (n = ::recv(s, part, sizeof part, 0)) > 0;) uploaded += n, ::usleep(20000);
      ::close(s);
    }
  });

  {
    kit::Kit k(kit::library(), [](model::Settings& s) { s.consent = model::Consent::Yes; }, true);
    k.zone(), k.key("sk-invented-0123456789abcdef"), k.network("Harbour", "invented-password");
    k.d.net_.mapHost("api.openai.com", 443, ntohs(a.sin_port)), k.d.net_.mapListen(80, 0);
    k.d.audio_.source = sim::counter;
    std::atomic<int> pauses{0};
    std::atomic<bool> slow{false};
    std::atomic<int64_t> next{0};
    k.d.card_.wait = [&](int64_t us) {               // called by the one task that holds the card at that moment
      if (slow && k.d.world.us() >= next) next = k.d.world.us() + 1500000, pauses++, us = 500000;
      k.d.world.sleep(us);
    };
    need(k.on(20000), "did not start");
    need(k.d.until([&] { return k.value("wifi") == 1 && k.d.net_.localPort(80); }, 30000, 200), "no network");
    k.d.until([&] { return uploaded > 0; }, 15000, 100);
    std::thread app([&] {
      const int port = k.d.net_.localPort(80);
      for (int n = 1; !stop; n = n % 26 + 1) downloaded += get(port, "/wav?num=" + std::to_string(n)), downloaded += get(port, "/api/notes?offset=0&limit=50");
    });
    slow = true;
    for (int round = 0; round < rounds; round++) {
      const int before = k.value("notes");
      // Enough steps through the list that going Home needs a full refresh, and the recording begins while that runs.
      for (int i = 0; i < 12; i++) k.other(), k.d.run(750);
      k.other(700), k.d.run(200);
      const size_t opened = k.d.audio_.inputOpened.size();
      if (round == 1) {                              // held: the press that ends it is a release
        k.d.button(k.lower(true), true), k.d.run(3000);
        need(k.value("recording") == 1, "a held press was not seen");
        k.d.run(seconds * 1000);
        need(k.value("recording") == 1, "a held press was lost");
        k.d.button(k.lower(true), false);
      } else {
        k.select(), k.d.run(3000);
        need(k.value("recording") == 1, "the press that starts was lost");
        k.d.run(seconds * 1000);
        k.select();
      }
      need(k.d.until([&] { return k.value("recording") == 0; }, 20000, 100), "the press that ends was lost");
      k.d.run(2500);
      need(k.value("notes") == before + 1, "a recording is missing");
      need(k.d.audio_.inputOpened.size() == opened + 1, "the microphone was not opened once");
    }
    stop = true;
    app.join();
    need(downloaded > 1000000, "the app got only " + std::to_string(downloaded) + " bytes");
    need(uploaded > 1000, "nothing was uploaded");
    need(pauses > 5, "the card paused only " + std::to_string(pauses) + " times");
    k.d.pullPower();
    int recordings = 0;
    size_t samples = 0;
    const cardtest::Report r = cardtest::examine(k.d.card_.image);
    for (const auto& e : r.errors) need(false, "card: " + e);
    for (const auto& [path, f] : r.files) {
      std::vector<int16_t> s;
      if (!path.ends_with(".WAV") || !cardtest::wavSamples(cardtest::contents(k.d.card_.image, f), s) || s.size() < size_t(seconds) * 16000 * 9 / 10) continue;
      size_t gaps = 0;
      for (size_t i = 1; i < s.size(); i++) gaps += (int(s[i]) + 15000) != (int(s[i - 1]) + 15001) % 30011;
      if (gaps > s.size() / 2) continue;             // one of the invented notes that were there before
      recordings++, samples += s.size();
      need(!gaps, path + ": " + std::to_string(gaps) + " places where a sample is missing, repeated or changed");
    }
    need(recordings == rounds, std::to_string(recordings) + " of " + std::to_string(rounds) + " recordings on the card");
    int full = 0, partial = 0;                       // refreshes that ran while the microphone was open
    for (const auto& x : k.d.panel_.log)
      for (const int64_t us : k.d.audio_.inputOpened)
        if (x.endMs > us / 1000 && x.startMs < us / 1000 + seconds * 1000) (x.kind == platform::Refresh::Full ? full : partial)++;
    need(full >= rounds && partial + (seconds < 60) >= 1, "the screen was not busy while recording");
    std::printf("SIMULATED, real threads: %d recordings with %zu samples, %d card pauses of 500 ms, %d full and %d partial refreshes while recording, %lld bytes downloaded, %lld uploaded: %d failed\n",
                recordings, samples, pauses.load(), full, partial, (long long)downloaded, (long long)uploaded, bad);
  }
  ::shutdown(provider, SHUT_RDWR), ::close(provider);
  const int s = dial(ntohs(a.sin_port));             // lets a waiting accept return
  if (s >= 0) ::close(s);
  upstream.join();
  return bad != 0;
}
