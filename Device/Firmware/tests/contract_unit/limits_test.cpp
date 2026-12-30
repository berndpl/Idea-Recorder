// Limits of the links to the app, exactly: with a clock that moves only when something waits.
#include "services/ble_link.h"
#include "services/http_server.h"
#include "tests/check.h"
#include "tests/support/fake_host.h"
#include "tests/support/fake_library.h"
#include "tests/support/link_board.h"

namespace {
// The other side of one HTTP connection: `sends` arrives one byte each `every` ms, and `takes` bytes find room.
struct Slow final : platform::Stream {
  support::TestClock& clock;
  std::string sends, got;
  int64_t every;
  size_t at = 0, takes;
  Slow(support::TestClock& c, std::string s, int64_t ms, size_t t = SIZE_MAX) : clock(c), sends(std::move(s)), every(ms), takes(t) {}
  int read(void* d, size_t, int64_t limit) override {
    if (at == sends.size() || every > limit) return clock.pass(limit), -1;
    return clock.pass(every), *static_cast<char*>(d) = sends[at++], 1;
  }
  bool write(const void* d, size_t n, int64_t limit) override {
    if (got.size() + n > takes) return clock.pass(limit), false;
    return got.append(static_cast<const char*>(d), n), true;
  }
  void close() override {}
};
struct Place final : platform::Stream {             // takes a place of the server while `next` runs
  std::function<void()> next;
  int read(void*, size_t, int64_t) override { if (next) next(); return -1; }
  bool write(const void*, size_t, int64_t) override { return true; }
  void close() override {}
};
struct Paced final : platform::Stream {              // reads steadily, so many bytes a millisecond
  Slow asks;
  double pace, waits = 0;
  Paced(support::TestClock& c, std::string s, double p) : asks(c, std::move(s), 0), pace(p) {}
  int read(void* d, size_t n, int64_t limit) override { return asks.read(d, n, limit); }
  bool write(const void* d, size_t n, int64_t limit) override {
    waits += double(n) / pace;
    asks.clock.pass(int64_t(waits)), waits -= double(int64_t(waits));
    return asks.write(d, n, limit);
  }
  void close() override {}
};
struct Radio final : sim::Bluetooth {                // a phone that takes packets, or none
  explicit Radio(platform::Clock& c) : sim::Bluetooth(c) {}
  bool room = true;
  int largest = 600;
  std::vector<std::string> sent;
  bool notify(int, platform::Characteristic c, std::string_view v) override {
    if (room && c == platform::Characteristic::Replies) sent.emplace_back(v);
    return room;
  }
  bool linked(int) override { return true; }
  int payload(int) override { return largest; }
};
struct Board final : support::LinkBoard {
  Radio radio{clock()};
  sim::Bluetooth& bluetooth() override { return radio; }
};
struct Rig {
  Board board;
  support::FakeHost host{board.clock()};
  support::FakeLibrary library;
  services::DeviceSettings settings{board, host};
  services::Connection connection{board, settings, host, 80};
};
}  // namespace

TEST(REQ_PWR_3_http_request_has_10_s_to_arrive) {
  Rig r;
  services::HttpServer server(r.board, r.library, r.connection, r.host, 80);
  const std::string request = "GET /api/device HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n";
  Slow late(r.board.clock(), request, 700);
  int64_t t = r.board.clock().ms();
  server.handle(late);
  CHECK_EQ(r.board.clock().ms() - t, 10000);
  CHECK(late.got.starts_with("HTTP/1.1 408"));
  const auto n = int64_t(request.size());
  Slow just(r.board.clock(), request, 9900 / n);
  t = r.board.clock().ms();
  server.handle(just);
  CHECK(r.board.clock().ms() - t > 9800 && just.got.starts_with("HTTP/1.1 200"));
}
TEST(REQ_PWR_3_http_reader_may_stall_for_15_s) {
  Rig r;
  r.library.add(2, 1893553445, true, 60000);
  services::HttpServer server(r.board, r.library, r.connection, r.host, 80);
  Slow reader(r.board.clock(), "GET /wav?num=2 HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n", 0, 50000);
  const int64_t t = r.board.clock().ms();
  server.handle(reader);
  CHECK(reader.got.starts_with("HTTP/1.1 200") && reader.got.size() > 30000);
  CHECK_EQ(r.board.clock().ms() - t, 15000);
}
TEST(REQ_PWR_3_bluetooth_may_stall_for_8_s_and_packets_have_512_bytes) {
  Rig r;
  r.library.add(2, 1893553445, true, 60000);
  services::BleLink link(r.board, r.library, r.connection, r.settings, r.host);
  link.connected(1), link.paired(1, true), link.step();
  link.written(1, platform::Characteristic::Commands, "get 2 0 pcm");
  for (int i = 0; i < 3; i++) link.step();
  size_t largest = 0;
  for (const auto& p : r.board.radio.sent) largest = std::max(largest, p.size());
  CHECK_EQ(largest, size_t(512));                    // though the radio offers more
  r.board.radio.room = false, link.step();
  CHECK(link.moving());
  r.board.clock().pass(7999), link.step();
  CHECK(link.moving() && r.host.events().find("X2") == std::string::npos);
  r.board.clock().pass(1), link.step();
  CHECK(!link.moving() && r.host.events().find("X2") != std::string::npos);
}
// Takes `perSecond` bytes a second: never stalls, and would hold a task for an hour.
struct Trickle final : platform::Stream {
  support::TestClock& clock;
  std::string sends = "GET /wav?num=2 HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n", got;
  size_t at = 0, perSecond;
  Trickle(support::TestClock& c, size_t n) : clock(c), perSecond(n) {}
  int read(void* d, size_t, int64_t) override { return at == sends.size() ? -1 : (*static_cast<char*>(d) = sends[at++], 1); }
  bool write(const void* d, size_t n, int64_t) override { return clock.pass(int64_t(n * 1000 / perSecond)), got.append(static_cast<const char*>(d), n), true; }
  void close() override {}
};
TEST(REQ_PWR_3_http_reader_below_2_KB_per_second_is_given_up_after_30_s) {
  Rig r;
  r.library.add(2, 1893553445, true, 600000);
  services::HttpServer server(r.board, r.library, r.connection, r.host, 80);
  Trickle slow(r.board.clock(), 1900);
  int64_t t = r.board.clock().ms();
  server.handle(slow);
  const int64_t took = r.board.clock().ms() - t, piece = 1000 * int64_t(4096) / 1900 * 4;
  CHECK(slow.got.size() < 100000 && took >= 30000 && took < 30000 + std::min<int64_t>(piece, 4900));
  Trickle fine(r.board.clock(), 2300);
  t = r.board.clock().ms();
  server.handle(fine);
  CHECK(fine.got.size() > 1000000 && r.board.clock().ms() - t > 400000);
}
// The app may ask for 50 and then for 49 of ten notes: the same length, and another answer.
TEST(X_HTTP_a_kept_page_answers_only_its_own_question) {
  Rig r;
  for (uint32_t n = 1; n <= 10; n++) r.library.add(n, 1893553445 + n, true, 60000);
  services::HttpServer server(r.board, r.library, r.connection, r.host, 80);
  for (const char* limit : {"50", "49", "50", "49", "48", "49"}) {
    Slow ask(r.board.clock(), "GET /api/notes?limit=" + std::string(limit) + " HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n", 0);
    server.handle(ask);
    CHECK(ask.got.starts_with("HTTP/1.1 200"));
    CHECK(ask.got.find("\"limit\":" + std::string(limit)) != std::string::npos);
  }
}
// One byte now and then, from as many clients as there are places: the last to come may not hold out the app for 10 s.
TEST(X_HTTP_clients_that_drip_have_little_time_when_all_places_are_taken) {
  Rig r;
  services::HttpServer server(r.board, r.library, r.connection, r.host, 80);
  struct Nested final : platform::Stream {           // while this one waits, the next connection comes
    support::TestClock& clock;
    std::function<void()> next;
    explicit Nested(support::TestClock& c) : clock(c) {}
    int read(void* d, size_t, int64_t limit) override {
      if (next) { auto n = std::move(next); next = nullptr; n(); }
      if (limit < 500) return clock.pass(limit), -1;
      return clock.pass(500), *static_cast<char*>(d) = 'G', 1;
    }
    bool write(const void*, size_t, int64_t) override { return true; }
    void close() override {}
  };
  Nested a(r.board.clock()), b(r.board.clock()), c(r.board.clock());
  int64_t took = 0;
  a.next = [&] { server.handle(b); };
  b.next = [&] { const int64_t t = r.board.clock().ms(); server.handle(c); took = r.board.clock().ms() - t; };
  server.handle(a);
  CHECK(took >= 1000 && took <= 1200);
}
// Clients that ask for a long list and do not read it: with all places taken the last one goes after 5 s, not 15.
TEST(X_HTTP_4_readers_that_stall_go_sooner_when_all_places_are_taken) {
  Rig r;
  for (uint32_t i = 1; i <= 50; i++) r.library.add(i, 1893553445 + i, true, 1600);
  services::HttpServer server(r.board, r.library, r.connection, r.host, 80);
  struct Nested final : platform::Stream {
    std::function<void()> next;
    int read(void*, size_t, int64_t) override { if (next) next(); return -1; }
    bool write(const void*, size_t, int64_t) override { return true; }
    void close() override {}
  } a, b;
  const std::string ask = "GET /api/notes?offset=0&limit=50 HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n";
  int64_t stalled = 0;
  b.next = [&] {
    Slow reader(r.board.clock(), ask, 0, 20000);
    const int64_t t = r.board.clock().ms();
    server.handle(reader);
    stalled = r.board.clock().ms() - t;
  };
  a.next = [&] { server.handle(b); };
  server.handle(a);
  CHECK_EQ(stalled, 5000);
}
// ... and one that reads steadily needs 20 KB/s then; alone it may take its time.
TEST(X_HTTP_4_slow_readers_go_only_when_all_places_are_taken) {
  Rig r;
  for (uint32_t i = 1; i <= 50; i++) {
    r.library.add(i, 1893553445 + i, true, 1600);
    r.library.change(i, [&](auto& e) { std::string m; for (int k = 0; k < 748; k++) m += (k ? "," : "") + std::to_string(1000 + k * 250); support::FakeLibrary::part(e, services::Part::Moments) = m; });
  }
  services::HttpServer server(r.board, r.library, r.connection, r.host, 80);
  const auto whole = [&](double pace, bool crowded) {
    Paced reader(r.board.clock(), "GET /api/notes?offset=0&limit=50 HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n", pace);
    Place a, b;
    b.next = [&] { server.handle(reader); };
    a.next = [&] { server.handle(b); };
    if (crowded) server.handle(a); else server.handle(reader);
    CHECK(reader.asks.got.starts_with("HTTP/1.1 200"));
    const std::string& got = reader.asks.got;
    const size_t head = got.find("\r\n\r\n"), length = got.find("Content-Length: ");
    CHECK(head != got.npos && length < head && got.find("187750]") != got.npos);          // with the last of 748 Moments
    return got.size() - head - 4 == size_t(std::atoi(got.c_str() + length + 16));
  };
  CHECK(whole(15, false));
  CHECK(!whole(19, true));
  CHECK(whole(22, true));
}
