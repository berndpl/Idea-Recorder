// The one thing Ideas may ask over the USB cable (app/cable.cpp), with the release image's wiring: no console.
#include "tests/check.h"
#include "tests/device/kit.h"

using kit::Kit;

namespace {
// The application as in a release image: the port reaches only cable().
struct Wired : Kit {
  explicit Wired(int notes = 3, const std::function<void(model::Settings&)>& settings = {}) : Kit(notes, settings) {
    options.console = nullptr, options.cable = &port;
    d.computer = true;
    CHECK(on());
    d.run(3000);
  }
  bool pairs() { return d.bluetooth_.pairingAllowed(); }
};
bool ok(const std::string& s) { return s.rfind("IDEAS OK Ideas Recorder", 0) == 0; }
}  // namespace

TEST(REQ_WIRE_1_a_request_opens_connect_without_a_button) {
  Wired k;
  CHECK(!k.pairs());
  CHECK(ok(k.ask("IDEAS CONNECT")));
  k.d.run(300);
  CHECK(k.pairs());
  CHECK_EQ(k.ask("IDEAS DONE"), "IDEAS OK");
  k.d.run(300);
  CHECK(!k.pairs());
}
TEST(REQ_WIRE_1_plugging_in_alone_opens_nothing) {
  Wired k;
  for (int i = 0; i < 4; i++) {
    k.d.computer = !k.d.computer, k.d.run(5000);
    CHECK(!k.pairs());
  }
}
TEST(REQ_WIRE_2_it_closes_after_5_minutes_and_a_new_request_starts_them_again) {
  Wired k;
  CHECK(ok(k.ask("IDEAS CONNECT")));
  k.d.run(200 * 1000);
  CHECK(ok(k.ask("IDEAS CONNECT")));
  k.d.run(295 * 1000);
  CHECK(k.pairs());
  k.d.run(8 * 1000);
  CHECK(!k.pairs() && k.d.awake());
}
TEST(REQ_WIRE_2_a_press_closes_it) {
  Wired k;
  CHECK(ok(k.ask("IDEAS CONNECT")));
  k.d.run(1000), k.select(), k.d.run(1000);
  CHECK(!k.pairs());
  CHECK_EQ(k.ask("IDEAS DONE"), "IDEAS OK");         // late, and without effect
}
TEST(REQ_WIRE_2_connect_opened_by_hand_stays_the_hands) {
  Wired k;
  k.both(3300), k.d.run(1000);
  CHECK(k.pairs());
  CHECK(ok(k.ask("IDEAS CONNECT")));
  k.ask("IDEAS DONE"), k.d.run(1000);
  CHECK(k.pairs());
}
TEST(REQ_WIRE_3_a_recording_is_never_interrupted) {
  Wired k;
  k.select(), k.d.run(2000);
  CHECK_EQ(k.ask("IDEAS CONNECT"), "IDEAS BUSY");
  CHECK(!k.pairs());
  k.select(), k.d.run(4000);
  CHECK(ok(k.ask("IDEAS CONNECT")));
}
TEST(REQ_WIRE_4_nothing_else_gets_an_answer) {
  Wired k;
  for (const char* line : {"SCREEN?", "STATUS?", "TAP select", "IDEAS", "IDEAS CONNECT now", "ideas connect", "IDEAS NOTES", "x"}) {
    CHECK_EQ(k.ask(line), "");
    CHECK(!k.pairs());
  }
}
TEST(REQ_WIRE_2_a_running_join_ends_before_it_closes) {
  Wired k;
  sim::AccessPoint slow;
  slow.name = "Slow Net", slow.password = "invented-password", slow.joinMs = 12000;
  k.d.wifi_.set({slow});
  CHECK(ok(k.ask("IDEAS CONNECT")));
  k.d.run(4000);
  CHECK(k.phoneSends('P', std::string(1, 1)));       // a new phone pairs
  k.d.run(289 * 1000);
  CHECK(k.phoneSends('W', "\xAA" "Slow Net\ninvented-password"));
  k.d.run(10 * 1000);                                // past the 5 minutes, and still joining
  CHECK(k.pairs());
  CHECK(k.d.until([&] { return !k.pairs(); }, 20000, 50));
  CHECK(k.d.store_.values["networks"].find("Slow Net") != std::string::npos);
}
TEST(REQ_WIRE_3_busy_while_playing_and_during_undo) {
  for (const bool remove : {false, true}) {            // Play, Delete
    Wired k;
    k.other(), k.d.run(1000), k.select(), k.d.run(1500), k.other(), k.d.run(600);
    if (remove) k.twice(false);
    else k.other();
    k.d.run(600);
    k.select(), k.d.run(1200);
    CHECK_EQ(k.ask("IDEAS CONNECT"), "IDEAS BUSY");
    CHECK(!k.pairs());
  }
}
TEST(REQ_WIRE_3_without_a_card_it_is_busy) {
  Kit k(0);
  k.options.console = nullptr, k.options.cable = &k.port;
  k.d.card_.present = false;
  k.d.powerOn(), k.d.run(8000);
  CHECK_EQ(k.ask("IDEAS CONNECT"), "IDEAS BUSY");
}
