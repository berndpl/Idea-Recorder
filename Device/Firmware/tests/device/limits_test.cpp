// How long work may keep the device awake (REQ-PWR-3), and how the panel is cared for (REQ-EPD-2 and 3): exactly.
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <thread>

#include "services/screen.h"
#include "tests/check.h"
#include "tests/device/kit.h"

using kit::Kit;

namespace {
// Seconds from the last press until sleep, looking each half second. `each` is called with the time so far.
double asleepAfter(Kit& k, int64_t press, const std::function<void(int64_t)>& each = {}) {
  while (!k.d.asleep() && k.d.nowMs() - press < 1500 * 1000) {
    if (each) each(k.d.nowMs() - press);
    k.d.run(500);
  }
  return double(k.d.nowMs() - press) / 1000;
}
int64_t press(Kit& k) { k.other(); return k.d.nowMs(); }
bool get(Kit& k) {
  const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  sockaddr_in a{};
  a.sin_family = AF_INET, a.sin_port = htons(uint16_t(k.d.net_.localPort(80))), a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  const std::string s = "GET /api/device HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n";
  const bool ok = ::connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0 && ::send(fd, s.data(), s.size(), 0) > 0;
  for (int i = 0; ok && i < 8; i++) std::this_thread::sleep_for(std::chrono::milliseconds(2)), k.d.run(10);
  ::close(fd);
  return ok;
}
}  // namespace

TEST(REQ_PWR_2_a_computer_keeps_it_awake_for_10_minutes) {
  Kit k(3);
  k.d.computer = true;
  CHECK(k.on());
  const double s = asleepAfter(k, press(k));
  CHECK(s > 598 && s < 604);
}
TEST(REQ_PWR_2_connect_stays_for_5_minutes) {
  Kit k(3);
  CHECK(k.on());
  k.other(500), k.d.run(600);
  for (int i = 0; i < 9; i++) k.other(), k.d.run(300);
  k.select();
  const int64_t t = k.d.nowMs();
  const double s = asleepAfter(k, t);
  CHECK(s > 298 && s < 304);
}
TEST(AC_PWR_2_app_requests_delay_sleep_by_10_minutes_at_most) {
  Kit k(3);
  k.network("Harbour", "password1");
  CHECK(k.on());
  k.d.run(6000);
  int answered = 0;
  int64_t next = 0;
  const double s = asleepAfter(k, press(k), [&](int64_t t) { if (t >= next) answered += get(k), next = t + 6000; });
  CHECK(answered > 90);
  CHECK(s > 658 && s < 666);                         // the usual 60 s and the 10 minutes
}
// The provider answers each upload at once with an error of its own. With 40 notes, one a minute, there is always work.
TEST(AC_PWR_2_waiting_online_work_delays_sleep_by_3_minutes_at_most) {
  const int provider = ::socket(AF_INET, SOCK_STREAM, 0);
  sockaddr_in a{};
  a.sin_family = AF_INET, a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  socklen_t size = sizeof a;
  ::bind(provider, reinterpret_cast<sockaddr*>(&a), sizeof a), ::listen(provider, 8), ::getsockname(provider, reinterpret_cast<sockaddr*>(&a), &size);
  std::atomic<int> uploads{0};
  std::thread upstream([&] {
    for (int s; (s = ::accept(provider, nullptr, nullptr)) >= 0; ::close(s)) {
      std::string in;
      char part[16384];
      size_t whole = SIZE_MAX;
      for (ssize_t n; in.size() < whole && (n = ::recv(s, part, sizeof part, 0)) > 0;) {
        in.append(part, size_t(n));
        const size_t head = in.find("\r\n\r\n"), length = in.find("Content-Length: ");
        if (head != std::string::npos && length < head) whole = head + 4 + std::strtoul(in.c_str() + length + 16, nullptr, 10);
      }
      if (in.size() < whole) continue;
      uploads++;
      const std::string reply = "HTTP/1.1 500 No\r\nContent-Length: 2\r\nConnection: close\r\n\r\n{}";
      ::send(s, reply.data(), reply.size(), 0);
    }
  });
  {
    auto v = kit::notes(40);
    for (auto& n : v) n.text = "", n.title = "", n.insights = false, n.seconds = 5;
    Kit k(v);
    k.network("Harbour", "password1"), k.key("sk-invented-key-1234567890"), k.d.net_.mapHost("api.openai.com", 443, ntohs(a.sin_port));
    k.set([](model::Settings& s) { s.consent = model::Consent::Yes; });
    CHECK(k.on());
    k.d.run(6000);
    const double s = asleepAfter(k, press(k));
    CHECK(uploads >= 3);
    CHECK(s > 236 && s < 246);
    if (s < 236 || s > 246) std::printf("  %.1f s, %d uploads\n", s, uploads.load());
  }
  ::shutdown(provider, SHUT_RDWR), ::close(provider);
  // On the Mac accept() may stay in place when its socket is closed: one last connection was not possible either.
  upstream.join();
}
TEST(REQ_EPD_3_a_large_change_refreshes_fully_after_8_and_any_after_40) {
  std::vector<bool> full;
  services::Screen* screen = nullptr;
  sim::Device d([&](platform::Board& b) {
    static services::Screen s(b);
    screen = &s;
    s.onShown([&](const services::Screen::Report& r) { full.push_back(r.full); });
    s.start();
    gfx::Canvas c;
    int n = 0;
    const auto show = [&](services::Screen::Change change) {
      c.clear(), c.fill({n % 100, 20, 30, 30}, gfx::Fill::Black), n++;
      s.show(c, gfx::Turn::None, change);
      s.waitSettled(10000);
    };
    using C = services::Screen::Change;
    show(C::Small);                                  // the first after a start is full
    for (int i = 0; i < 7; i++) show(C::Small);
    show(C::Large);                                  // after 7: not yet. It is the 8th itself
    show(C::Large);                                  // after 8
    for (int i = 0; i < 41; i++) show(C::Small);     // 40 partial ones, then a full one
    b.power().sleep(0);
  });
  d.powerOn(), d.run(120 * 1000);
  CHECK_EQ(full.size(), size_t(51));
  for (size_t i = 0; i < full.size(); i++) CHECK_EQ(bool(full[i]), i == 0 || i == 9 || i == 50);
}

// The low battery is looked at every 60 s.
TEST(REQ_PWR_8_low_battery_is_looked_at_every_minute) {
  Kit k(3, [](model::Settings& s) { s.sleepAfter = model::SleepAfter::Min5; });
  k.d.powerOn();
  const int64_t start = k.d.nowMs();
  k.d.run(8000);
  const auto charge = [&] { return k.value("place") == 18; };
  k.d.millivolts = 3300;
  CHECK(k.d.until(charge, 100000, 50));
  const int64_t first = k.d.nowMs() - start;
  CHECK(first > 59500 && first < 63000);
}
// The radio ends 2 hours after the last press.
TEST(REQ_RAD_radio_ends_after_2_hours) {
  Kit k(3);
  k.network("Harbour", "password1");
  CHECK(k.on());
  k.d.run(6000), k.other(500), k.d.run(900);
  for (int i = 0; i < 4; i++) k.other(), k.d.run(300);
  k.select();
  const int64_t t = k.d.nowMs();
  k.d.run(1500);
  CHECK_EQ(k.value("place"), 16);
  k.d.run(7190 * 1000);
  CHECK_EQ(k.value("place"), 16);
  CHECK(k.d.until([&] { return k.d.asleep(); }, 60000, 100));       // and then to sleep: nobody is there
  CHECK(k.d.nowMs() - t > 7199 * 1000 && k.d.nowMs() - t < 7206 * 1000);
}
