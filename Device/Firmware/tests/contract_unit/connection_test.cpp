// The radio's rules (REQ-NET, REQ-CON-3 to 10) with a clock the test moves. Nothing here waits for real time.
#include <future>

#include "services/connection.h"
#include "tests/check.h"
#include "tests/support/fake_host.h"
#include "tests/support/link_board.h"

using connect::Trouble;
using services::NetworkChange;

namespace {
constexpr int64_t kNow = 1893553445;
struct Rig {
  support::LinkBoard board;
  support::FakeHost host{board.clock()};
  std::unique_ptr<services::DeviceSettings> settings;
  std::unique_ptr<services::Connection> link;
  std::vector<std::string> statuses;
  bool serving = false;
  explicit Rig(std::vector<std::pair<std::string, std::string>> saved = {}) {
    model::Networks n;
    for (auto& [name, password] : saved) n.put(name, password, false);
    if (!saved.empty()) board.store().set("networks", n.pack());
    board.wifi().time = kNow;
    board.wifi().set({{.name = "Near", .password = "password-near", .rssi = -40}, {.name = "Mid", .password = "password-mid", .rssi = -60},
                      {.name = "Slow", .password = "password-slow", .rssi = -70, .joinMs = 5000}, {.name = "Mute", .password = "password-mute", .rssi = -75, .silent = true}});
    wake();
  }
  void wake() {                                     // each wake starts the program again
    link.reset();
    settings = std::make_unique<services::DeviceSettings>(board, host);
    link = std::make_unique<services::Connection>(board, *settings, host, 80);
    link->hook({.status = [this](int, const std::string& s) { statuses.push_back(s); }, .nearby = {}, .serve = [this](bool on) { serving = on; }, .changed = {}});
  }
  void run(int steps = 12) { for (int i = 0; i < steps; i++) link->step(); }
  int count(const std::string& what) { int n = 0; for (auto& l : board.wifi().log()) n += l == what || (what == "join" && l.starts_with("join ")); return n; }
  std::string send(const std::string& text) { statuses.clear(); link->received(1, text); run(); return statuses.empty() ? "" : statuses.back(); }
};
}  // namespace

TEST(REQ_NET_1_joins_once_at_each_wake_without_a_key) {
  Rig r({{"Near", "password-near"}});
  r.run();
  CHECK(r.link->state().up && r.serving && r.count("join") == 1);
  CHECK_EQ(r.board.net().announced(), std::string("Ideas Recorder Test:80"));
  r.board.clock().pass(3600 * 1000), r.run();
  CHECK(r.link->state().up && r.count("join") == 1);   // REQ-NET-3
  r.link->sleep(), r.run();
  CHECK(!r.board.wifi().radio && !r.serving && r.board.net().announced().empty());
}
TEST(REQ_NET_2_last_used_then_strongest) {
  Rig r({{"Mid", "password-mid"}, {"Slow", "password-slow"}, {"Near", "password-near"}});
  r.run();
  CHECK_EQ(r.link->state().network, std::string("Mid"));
  r.board.wifi().set({{.name = "Slow", .password = "password-slow", .rssi = -70}, {.name = "Near", .password = "password-near", .rssi = -50}, {.name = "Foreign", .password = "x", .rssi = -20}});
  r.board.wifi().drop(), r.run();
  CHECK_EQ(r.link->state().network, std::string("Near"));
  r.board.wifi().drop(), r.wake(), r.run();
  CHECK(r.board.wifi().log().back() != "join Slow" && r.link->saved()[0] == "Near");
}
TEST(REQ_NET_4_five_minutes_after_a_failure_and_at_once_after_a_wake) {
  Rig r({{"Near", "wrong-password"}});
  r.run();
  CHECK(r.count("join") == 1 && r.link->state().lastJoin == Trouble::Password && !r.board.wifi().radio);
  r.board.clock().pass(299 * 1000), r.run();
  CHECK_EQ(r.count("join"), 1);
  r.board.clock().pass(2000), r.run();
  CHECK_EQ(r.count("join"), 2);
  r.wake(), r.run();
  CHECK_EQ(r.count("join"), 3);
}
TEST(REQ_NET_5_no_network_or_low_battery_keeps_the_radio_off) {
  Rig none;
  none.run();
  CHECK(none.board.wifi().log().empty());
  Rig low({{"Near", "password-near"}});
  low.link->setLowBattery(true), low.run();
  CHECK(low.board.wifi().log().empty());
  low.link->setLowBattery(false), low.run();
  CHECK(low.link->state().up);
}
TEST(REQ_TIM_2_network_time_once_a_day) {
  Rig r({{"Near", "password-near"}});
  r.run();
  int64_t t = 0;
  CHECK(r.board.clock().utc(t) && t == kNow && r.count("time") == 1);
  r.board.clock().pass(3600 * 1000), r.wake(), r.run();
  CHECK_EQ(r.count("time"), 1);                        // the clock runs on through sleep
  r.board.clock().pass(23 * 3600 * 1000 - 60000), r.run();
  CHECK_EQ(r.count("time"), 1);
  r.board.clock().pass(2 * 60000), r.run();
  CHECK_EQ(r.count("time"), 2);
}
TEST(REQ_LOC_2_sync_off_keeps_wifi_and_connect_does_not_turn_it_on) {
  Rig r({{"Near", "password-near"}});
  r.run();
  r.link->setSync(false);
  CHECK(!r.serving && r.board.net().announced().empty() && r.link->state().up);
  r.link->open(), r.run();
  CHECK(!r.serving);
  r.link->setSync(true), r.run();
  CHECK(r.serving && !r.board.net().announced().empty());
}
TEST(REQ_CON_4_a_failure_costs_nothing) {
  Rig r({{"Near", "password-old"}});
  const auto stored = [&] { std::string s; r.board.store().get("networks", s); return s; };
  const std::string before = stored();
  r.link->open(), r.run();
  CHECK_EQ(r.send("Near\npassword-bad"), std::string("failed"));
  CHECK_EQ(stored(), before);
  CHECK(r.link->state().screen == connect::Screen::Problem && r.link->state().trouble == Trouble::Password);
  CHECK_EQ(r.send("Mute\npassword-mute"), std::string("failed"));
  CHECK_EQ(stored(), before);
  CHECK_EQ(r.send("Near\npassword-near"), std::string("joined 192.168.7.20"));
  CHECK(!r.board.store().contains("password-old") && r.board.store().contains("password-near"));
  r.link->leave();
  CHECK_EQ(r.send("Mid\npassword-mid"), std::string("closed"));
}
TEST(REQ_CON_4_a_store_that_fails_ends_in_failed) {
  Rig r;
  r.link->open(), r.run();
  r.board.store().broken = true;
  CHECK_EQ(r.send("Near\npassword-near"), std::string("failed"));
  CHECK(r.link->state().trouble == Trouble::Storage && r.link->saved().empty());
}
TEST(REQ_CON_2_and_7_events_in_the_middle_of_a_join) {
  Rig r({{"Slow", "password-slow"}});
  bool done = false;
  r.board.tasks().onSleep = [&] { if (!done) done = true, r.link->open(), r.link->received(1, "Near\npassword-near"); };
  r.run();                                             // the automatic join gives way to the user's network
  CHECK(r.statuses.back() == "joined 192.168.7.20" && r.link->state().network == "Near");
  Rig l;
  done = false;
  l.link->open(), l.run();
  l.board.tasks().onSleep = [&] { if (!done) done = true, l.link->leave(); };
  CHECK_EQ(l.send("Slow\npassword-slow"), std::string("closed"));
  CHECK(!l.link->state().up && l.link->saved().empty() && !l.board.wifi().radio);
}
TEST(REQ_CON_3_a_radio_that_never_answers) {
  Rig r;
  r.link->open();
  r.link->received(1, "Near\npassword-near");
  r.board.clock().pass(44000), r.link->watch();
  CHECK_EQ(r.statuses.back(), std::string("joining"));
  r.board.clock().pass(2000), r.link->watch();
  CHECK_EQ(r.statuses.back(), std::string("failed"));
}
TEST(platform_the_bluetooth_task_never_waits_for_the_store) {
  // BluetoothEvents::valueOf ends in these three calls. They must answer while a slow write is under way.
  Rig r;
  std::vector<std::future<void>> reads;
  int late = 0;
  r.board.store().onWrite = [&] {
    reads.push_back(std::async(std::launch::async, [&] { r.link->statusFor(1), r.link->nearby(), r.settings->describe(); }));
    late += reads.back().wait_for(std::chrono::seconds(1)) != std::future_status::ready;
  };
  r.link->open(), r.run();
  CHECK_EQ(r.send("Near\npassword-near"), std::string("joined 192.168.7.20"));
  CHECK_EQ(r.settings->apply("zone\nExample/Zone\n2030-01-01T00:00:00Z 60"), std::string("zone ok"));
  CHECK(reads.size() >= 2 && late == 0);
  r.board.store().onWrite = {};
}
TEST(AC_SET_4_sixth_network) {
  Rig r({{"a", ""}, {"b", ""}, {"c", ""}, {"d", ""}, {"e", ""}});
  r.link->open();
  CHECK_EQ(r.send("Near\npassword-near"), std::string("invalid"));
  CHECK(r.link->state().trouble == Trouble::Full && r.link->save("f", "") == NetworkChange::Full);
  CHECK_EQ(r.link->saved().size(), size_t(5));
}
TEST(X_BLE_3_nearby_list_is_short_and_strongest_first) {
  Rig r;
  std::vector<sim::AccessPoint> many{{.name = "Bad\nname", .rssi = -10}, {.name = "\xff\xfe", .rssi = -10}};
  for (int i = 0; i < 40; i++) many.push_back({.name = "Network with a long name " + std::to_string(100 + i), .rssi = -90 + i});
  r.board.wifi().set(many);
  r.link->open(), r.run();
  const std::string n = r.link->nearby();
  CHECK(n.size() <= 500 && n.size() > 400 && n.starts_with("Network with a long name 139\nNetwork with a long name 138\n"));
}
