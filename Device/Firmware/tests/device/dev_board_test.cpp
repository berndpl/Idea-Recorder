// The commands that device checks use on a development image (docs/VALIDATE.md, phase 2).
#include "tests/check.h"
#include "tests/device/kit.h"
#include "tests/support/card_check.h"

using kit::Kit;

TEST(DEV_a_known_sound_is_recorded_without_a_gap) {
  Kit k;
  CHECK(k.on());
  k.d.run(3000);
  CHECK_EQ(k.ask("SIGNAL 1"), std::string("OK"));
  k.select(), k.d.run(12000), k.select(), k.d.run(4000);
  CHECK_EQ(k.value("notes"), 1);
  const cardtest::Report r = cardtest::examine(k.d.card_.image);
  for (const auto& [path, f] : r.files) {
    std::vector<int16_t> s;
    if (!path.ends_with(".WAV")) continue;
    CHECK(cardtest::wavSamples(cardtest::contents(k.d.card_.image, f), s));
    CHECK(s.size() > 11 * 16000);
    size_t gaps = 0;
    for (size_t i = 1; i < s.size(); i++) gaps += uint16_t(s[i] - s[i - 1]) != 1;
    CHECK_EQ(gaps, 0u);
  }
}
TEST(DEV_test_notes_only_on_an_empty_card) {
  Kit k;
  CHECK(k.on());
  CHECK_EQ(k.ask("NOTES 24"), std::string("OK"));
  CHECK_EQ(k.value("notes"), 24);
  CHECK_EQ(k.ask("VIEW note"), std::string("OK"));
  k.settle();
  CHECK_EQ(k.value("page"), 0);
  CHECK(k.ask("NOTES 1").starts_with("ERR"));
  Kit old(3);
  CHECK(old.on());
  CHECK(old.ask("NOTES 5").starts_with("ERR"));
  CHECK_EQ(old.value("notes"), 3);
}
TEST(DEV_battery_clock_network_panel_restart) {
  Kit k(2);
  CHECK(k.on());
  k.d.run(3000);
  CHECK_EQ(k.ask("BATTERY 1"), std::string("ERR value"));
  CHECK_EQ(k.ask("BATTERY 3300"), std::string("OK"));
  k.d.run(130000);                                   // the level is looked at every 60 s; asleep in between
  k.d.press(true), k.d.run(3000);
  CHECK_EQ(k.ask("NETWORK Harbour|invented-password"), std::string("OK"));
  CHECK(k.d.store_.values["networks"].find("Harbour") != std::string::npos);
  CHECK_EQ(k.ask("CLOCK 1908000000"), std::string("OK"));
  const int starts = k.d.starts;
  k.port.in.push_back("RESTART");
  k.d.run(4000);
  CHECK_EQ(k.d.starts, starts + 1);
  CHECK_EQ(k.value("place"), 0);
  k.d.run(30000);                                    // the words about the network that is not there have passed
  CHECK_EQ(k.ask("PANEL busy"), std::string("OK"));
  k.select(), k.d.run(9000), k.select(), k.d.run(9000);
  CHECK_EQ(k.value("notes"), 3);                     // R-PWR-9: a recording needs no screen
}
