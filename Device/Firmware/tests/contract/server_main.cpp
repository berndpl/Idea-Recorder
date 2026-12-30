// The product's HTTP server and Bluetooth link with invented notes, for the contract clients.
// Usage: contract_server [http port] [bluetooth port]; 0 or nothing means any free port. Loopback only.
// Prints "ready <http port> <bluetooth port>", then obeys one command per line on standard input and answers each
// with one line. Ends with standard input.
#include <unistd.h>

#include <cstdio>
#include <iostream>
#include <sstream>

#include "services/ble_link.h"
#include "services/http_server.h"
#include "tests/support/fake_host.h"
#include "tests/support/fake_library.h"
#include "tests/support/link_board.h"

namespace {
constexpr int64_t kFirst = 1893553445;              // 2030-01-02T03:04:05Z

struct World {
  World(int http, int bluetooth, const char* name) : board(true, bluetooth), host(board.clock()), settings(board, host), connection(board, settings, host, 80),
      server(board, library, connection, host, 80), link(board, library, connection, settings, host) {
    if (name) host.called = name;                    // several servers are several Recorders
    board.net().mapListen(80, http);
    connection.hook({.status = [this](int p, const std::string& s) { link.status(p, s); }, .nearby = [this] { link.nearbyChanged(); },
                     .serve = [this](bool on) { server.serve(on); }, .changed = {}});
    std::vector<sim::AccessPoint> points{{.name = "Example Net", .password = "example-password", .rssi = -40},
                                         {.name = "Caf\xc3\xa9 \"4\" <b>", .password = "another-password", .rssi = -60, .joinMs = 400},
                                         {.name = "Open Net", .password = "", .rssi = -70}, {.name = "Slow Net", .password = "slow-password", .rssi = -80, .joinMs = 3000}};
    for (int i = 0; i < 30; i++) points.push_back({.name = "Neighbor number " + std::to_string(i) + " 0123456789", .password = "x", .rssi = -81 - i});
    board.wifi().set(points);
    connection.save("Example Net", "example-password");
    connection.start(), server.start(), ok = link.start();
  }
  support::LinkBoard board;
  support::FakeHost host;
  support::FakeLibrary library;
  services::DeviceSettings settings;
  services::Connection connection;
  services::HttpServer server;
  services::BleLink link;
  bool ok = false;
};

std::string obey(World& w, const std::string& line) {
  std::istringstream in(line);
  std::string what, a;
  uint32_t n = 0;
  in >> what;
  const auto on = [&] { in >> a; return a == "on"; };
  if (what == "notes") {                            // notes <count> <full|minimal>
    in >> n >> a;
    w.library.clear();
    for (uint32_t i = 1; i <= n; i++) w.library.add(i * 2, kFirst + i * 60, a == "full");   // numbers with gaps
  } else if (what == "add") {                       // add <number> <created, 0 for none> <samples> <full|minimal>
    int64_t created;
    uint32_t samples;
    in >> n >> created >> samples >> a;
    w.library.add(n, created, a == "full", samples);
  } else if (what == "state") {                     // state <number> <TextState>
    int state;
    in >> n >> state;
    w.library.change(n, [&](auto& e) { e.note.text = model::TextState(state); });
  } else if (what == "plain") {                     // no formatted text for this note
    in >> n;
    w.library.change(n, [](auto& e) { e.note.formatted = false; });
  } else if (what == "compact") {
    in >> n;
    w.library.change(n, [](auto& e) { support::FakeLibrary::part(e, services::Part::Compact) = "ID3" + std::string(20000, 'm'), e.note.compact = true; });
  } else if (what == "long") {                      // insights so large that a page has to be built twice
    in >> n;
    auto insights = support::FakeLibrary::insights("Long");
    for (int i = 0; i < 40; i++) insights.takeaways.push_back(std::string(300, 'x'));
    w.library.change(n, [&](auto& e) { support::FakeLibrary::part(e, services::Part::Insights) = model::toJson(insights); });
  } else if (what == "screenshot") {
    in >> a >> n;
    w.library.addScreenshot(a, "\x89PNG\r\n\x1a\n" + std::string(n - 8, 's'));
  } else if (what == "card") {
    in >> a;
    w.library.card = a == "missing" ? services::CardState::Missing : a == "foreign" ? services::CardState::Foreign : services::CardState::Ready;
    w.library.unreadableRows = a == "rows", w.library.unreadableParts = a == "parts", w.library.removeFails = a == "removal";
  } else if (what == "cutreads") { int k; in >> k; w.library.cutReads = k; }
  else if (what == "use") in >> n, w.host.use(n, true);
  else if (what == "free") in >> n, w.host.use(n, false);
  else if (what == "online") w.host.online = on();
  else if (what == "encoder") w.host.encoder = on();
  else if (what == "keybusy") w.host.keyBusy = on();
  else if (what == "broken") w.host.broken = w.board.store().broken = on();
  else if (what == "sync") w.connection.setSync(on());
  else if (what == "connect") on() ? w.connection.open() : w.connection.leave();
  else if (what == "wifi") {                        // wifi <on|off>: the access point comes back, or is gone
    if (on()) w.connection.tryNow(); else w.board.wifi().set({}), w.board.wifi().drop();
  } else if (what == "forget") w.connection.forget();
  else if (what == "cut") { int64_t k; in >> k; w.board.net().faults.cutAfter = k; }
  else if (what == "stall") w.board.net().faults.stall = on();
  else if (what == "nettime") w.settings.networkTime(kFirst);
  else if (what == "time") { int64_t t = 0; return w.board.clock().utc(t) ? "ok " + timing::isoUtc(t) : "ok unset"; }
  else if (what == "zone") return "ok " + std::to_string(w.settings.zone().offsetMinutes(kFirst));
  else if (what == "holds") { std::getline(in >> std::ws, a); return w.board.store().contains(a) || w.host.keyNow() == a ? "ok yes" : "ok no"; }
  else if (what == "events") return "ok " + w.host.events();
  else if (what == "announced") return "ok " + w.board.net().announced();
  else if (what == "outgoing") return "ok " + std::to_string(w.board.net().outgoing().size());
  else if (what == "address") return "ok " + std::to_string(w.board.bluetooth().address());
  else if (what == "screen") {
    const auto s = w.connection.state();
    return "ok " + std::to_string(int(s.screen)) + " " + std::to_string(int(s.trouble)) + " " + (s.up ? "up " : "down ") + s.name;
  } else return "unknown command";
  return "ok";
}
}  // namespace

int main(int argc, char** argv) {
  static World world(argc > 1 ? std::atoi(argv[1]) : 0, argc > 2 ? std::atoi(argv[2]) : 0, argc > 3 ? argv[3] : nullptr);
  int port = 0;
  for (int i = 0; i < 500 && !(port = world.board.net().localPort(80)); i++) world.board.tasks().sleep(10);
  if (!world.ok || !port) return std::puts("could not listen"), 1;
  std::printf("ready %d %d\n", port, world.board.bluetooth().port());
  std::fflush(stdout);
  for (std::string line; std::getline(std::cin, line);) std::printf("%s\n", obey(world, line).c_str()), std::fflush(stdout);
  _exit(0);                                         // the tasks live until power-off, as on the device
}
