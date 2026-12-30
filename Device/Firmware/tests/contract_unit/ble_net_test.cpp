#include "core/ble/protocol.h"
#include "tests/check.h"
#include "tests/support/link_board.h"

TEST(X_BLE_4_commands) {
  const auto get = ble::parse("get 7 4096 best");
  CHECK(get.verb == ble::Verb::Get && get.number == 7 && get.offset == 4096 && get.codec == ble::Codec::Best);
  CHECK(ble::parse("list").verb == ble::Verb::List && ble::parse("stop").verb == ble::Verb::Stop && ble::parse("text 4294967295").number == 4294967295u);
  const auto dated = ble::parse("delete 7 2030-01-02T03:04:05Z"), undated = ble::parse("delete 7 -");
  CHECK(dated.verb == ble::Verb::Delete && dated.created == 1893553445 && undated.verb == ble::Verb::Delete && undated.created == 0);
  for (const char* bad : {"", " list", "list ", "LIST", "text 4294967296", "text +7", "get 7 0 adpcm", "delete 7 1970-01-01T00:00:00Z", "delete 7"}) CHECK(ble::parse(bad).verb == ble::Verb::Bad);
}
TEST(X_BLE_5_packets_as_bytes) {
  CHECK_EQ(ble::done(), std::string("Eok"));           // no space: the app compares the rest with exactly "ok"
  CHECK_EQ(ble::error("not ready"), std::string("Eerror not ready"));
  CHECK(ble::dataHead(0x04030201) == std::string("D\x01\x02\x03\x04"));
  const ble::Header h{.kind = "pcm", .number = 7, .bytes = 320044, .samples = 160000, .rate = 16000, .start = 0};
  for (size_t room : {182, 512}) CHECK_EQ(ble::header(h, room), std::string("Hpcm 7 320044 160000 16000 0"));
  CHECK_EQ(ble::header(h, 20), std::string("Hpcm 7 320044 0 0 0"));
  CHECK(ble::header({.kind = "pcm", .number = 100, .bytes = 100044}, 20).empty());   // 21 bytes: cannot be said in 20
}
TEST(X_BLE_6_list_lines) {
  CHECK_EQ(ble::listLine(7, 320044, 1893553445, true), std::string("7 320044 2030-01-02T03:04:05Z 1\n"));
  CHECK_EQ(ble::listLine(8, 44, 0, false), std::string("8 44 - 0\n"));
}
TEST(simulated_net_reaches_only_mapped_hosts) {
  sim::Net net;
  const auto port = net.listen(8080);
  CHECK(!net.connect("api.example.com", 443, true, 100));
  net.mapHost("api.example.com", 443, net.localPort(8080));
  const auto out = net.connect("api.example.com", 443, true, 1000);
  const auto in = port->accept(1000);
  char got[8] = "";
  CHECK(out && in && out->write("hello", 5, 1000) && in->read(got, sizeof got, 1000) == 5 && std::string(got) == "hello");
  CHECK_EQ(in->read(got, sizeof got, 50), -1);          // silence is an error after the limit
  out->close();
  CHECK_EQ(in->read(got, sizeof got, 1000), 0);         // a clean end is not
  net.faults.noRoute = true;
  CHECK(!net.connect("api.example.com", 443, true, 100) && !net.connect("api.example.com", 80, false, 100));
  const auto log = net.outgoing();
  CHECK(log.size() == 4 && !log[0].reached && log[1].reached && log[1].encrypted && !log[2].reached && log[3].port == 80);
}
