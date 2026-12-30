#include "core/net/http_client.h"
#include "services/net_adapter.h"
#include "tests/check.h"
#include "tests/support/online_board.h"

using net::Client;
using net::Fault;

namespace {
struct Rig {
  standin::Board board;
  services::BoardTransport transport{board};
  uint8_t buffer[1024];
  bool stop = false;
  Client client{transport, buffer, sizeof buffer, [this] { return stop; }};
  net::Request request;
  net::Reply reply;
  std::string body;
  Rig() { request.host = "example.test"; }
  Fault run(standin::Script s) {
    board.network.server = [s](const standin::Seen&) { return s; };
    return client.fetch(request, reply, body);
  }
  Fault run(const std::string& s) { standin::Script x; x.reply = s; return run(x); }
};
}  // namespace

TEST(http_sized_chunked_and_open_ended_replies) {
  for (const size_t chunk : {size_t(1), size_t(7), size_t(5000)}) {
    Rig r;
    standin::Script s;
    s.chunk = chunk;
    s.reply = "HTTP/1.1 200 OK\r\nContent-Length: 5\r\nX-A:  b \r\n\r\nhellomore";
    CHECK(r.run(s) == Fault::None);
    CHECK_EQ(r.body, std::string("hello"));
    CHECK_EQ(r.reply.header("x-a"), std::string_view("b"));
    s.reply = "HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3;x=y\r\nabc\r\nA\r\n0123456789\r\n0\r\nT: 1\r\n\r\n";
    CHECK(r.run(s) == Fault::None);
    CHECK_EQ(r.body, std::string("abc0123456789"));
    s.reply = "HTTP/1.0 200 OK\r\n\r\nuntil the end";
    CHECK(r.run(s) == Fault::None);
    CHECK_EQ(r.body, std::string("until the end"));
  }
}
TEST(http_refuses_what_is_wrong) {
  Rig r;
  CHECK(r.run("HTTP/1.1 200 OK\r\nContent-Length: 9\r\n\r\nshort") == Fault::Cut);
  CHECK(r.body.empty());
  CHECK(r.run("HTTP/1.1 200 OK\r\nContent-Length: 1\r\nContent-Length: 2\r\n\r\nxx") == Fault::Broken);
  CHECK(r.run("HTTP/1.1 200 OK\r\nContent-Length: -1\r\n\r\nxx") == Fault::Broken);
  CHECK(r.run("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nzz\r\n") == Fault::Broken);
  CHECK(r.run("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabcX\r\n0\r\n\r\n") == Fault::Broken);
  CHECK(r.run("SSH-2.0-x\r\n") == Fault::Broken);
  CHECK(r.run("HTTP/1.1 200 OK\r\nX: " + std::string(9000, 'x') + "\r\n\r\n") == Fault::Broken);
  CHECK(r.run("") == Fault::Cut);
  r.request.maxReply = 10;
  CHECK(r.run("HTTP/1.1 200 OK\r\nContent-Length: 11\r\n\r\n01234567890") == Fault::TooBig);
  CHECK(r.run("HTTP/1.1 200 OK\r\n\r\n01234567890") == Fault::TooBig);
  CHECK(r.run("HTTP/1.1 302 Found\r\nLocation: https://elsewhere.test/\r\n\r\n") == Fault::Redirect);
  r.request.headers = {{"Authorization", "a\r\nX: y"}};
  CHECK(r.run("HTTP/1.1 200 OK\r\n\r\n") == Fault::Source);
  r.board.network.reachable = false;
  CHECK(r.run("") == Fault::Connect);
}
TEST(http_every_wait_ends) {
  Rig r;
  r.request.replyMs = 20'000;
  standin::Script s;
  s.closes = false;
  int64_t start = r.board.time.now;
  CHECK(r.run(s) == Fault::Timeout);
  CHECK(r.board.time.now - start <= 21'000);
  s.reply = "HTTP/1.1 200 OK\r\nContent-Length: 1000\r\n\r\n" + std::string(1000, 'x');
  s.chunk = 1, s.pauseMs = 400;                   // trickles: every single wait is short, the whole is not
  start = r.board.time.now;
  CHECK(r.run(s) == Fault::Timeout);
  CHECK(r.board.time.now - start <= 41'000);
  net::TextSource big(std::string(300'000, 'x'));
  r.request.method = "POST", r.request.body = &big, r.request.sendMs = 10'000;
  r.board.network.bytesPerSecond = 1000;
  start = r.board.time.now;
  CHECK(r.run(s) == Fault::Timeout);
  CHECK(r.board.time.now - start <= 15'000);
}
TEST(AC_PRV_2_cancel_within_five_seconds) {
  for (const int phase : {0, 1}) {
    Rig r;
    net::TextSource big(std::string(300'000, 'x'));
    r.request.method = "POST", r.request.body = &big;
    int64_t asked = 0;
    standin::Script s;
    s.closes = false;
    if (phase == 0) r.board.network.onByte = [&] { if (r.board.time.now > 1500 && !asked) asked = r.board.time.now, r.stop = true; };
    else r.board.network.server = nullptr;
    if (phase == 1) {
      net::Client c(r.transport, r.buffer, sizeof r.buffer, [&] { if (r.board.time.now > 9000 && !asked) asked = r.board.time.now; return asked != 0; });
      r.board.network.server = [&](const standin::Seen&) { return s; };
      CHECK(c.fetch(r.request, r.reply, r.body) == Fault::Cancelled);
    } else {
      CHECK(r.run(s) == Fault::Cancelled);
    }
    CHECK(asked && r.board.time.now - asked < 5000);
    CHECK_EQ(r.board.network.open, size_t(0));
  }
}
TEST(http_early_refusal_is_read) {
  Rig r;
  net::TextSource big(std::string(300'000, 'x'));
  r.request.method = "POST", r.request.body = &big;
  CHECK(r.run("HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n") == Fault::None);
  CHECK_EQ(r.board.network.seen.back().body.size(), size_t(300'000));
  r.board.network.cut = [](const standin::Seen&) { return size_t(50'000); };
  CHECK(r.run("HTTP/1.1 200 OK\r\n\r\n") == Fault::Cut);
}
TEST(http_addresses) {
  net::Url u;
  CHECK(net::parseUrl("https://a.test:8443/x?y=1#z", u) && u.host == "a.test" && u.port == 8443 && u.target == "/x?y=1" && u.encrypted);
  CHECK(net::parseUrl("http://a.test", u) && u.port == 80 && u.target == "/");
  for (const char* s : {"ftp://a", "http://", "http://a:0/", "http://a:99999/", "http://u@b/", "http://a/ b", "http://a\r\n/"}) CHECK(!net::parseUrl(s, u));
}
TEST(http_damaged_replies_do_no_harm) {
  const std::string good = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nA: b\r\n\r\n3\r\nabc\r\nA\r\n0123456789\r\n0\r\n\r\n";
  uint32_t seed = 9;
  Rig r;
  for (int i = 0; i < 20'000; i++) {
    std::string s = good;
    for (int k = 0; k < 2; k++) seed = seed * 1664525 + 1013904223, s[(seed >> 8) % s.size()] = char(seed >> 24);
    r.board.network.seen.clear();
    r.run(s);
    CHECK(r.body.size() <= r.request.maxReply);
  }
}
