// Rules of the radio links, buttons, names and text lines.
#include <cctype>

#include "boards/waveshare_154/logic/edges.h"
#include "boards/waveshare_154/logic/identity.h"
#include "boards/waveshare_154/logic/joining.h"
#include "boards/waveshare_154/logic/lines.h"
#include "boards/waveshare_154/logic/pairing.h"
#include "tests/check.h"

using namespace w154;

TEST(R_LOC_2_refused_pairings_do_not_count) {
  PairingRules p;
  for (int i = 0; i < 20; i++) p.failed();             // Connect is closed
  CHECK(!p.newAddressDue(0));
  p.allow(true);
  p.failed(), p.failed();
  CHECK(!p.newAddressDue(0));
  p.failed();
  CHECK(p.newAddressDue(0));
}
TEST(S7_06_new_address_after_three_failures_in_a_row_every_ten_minutes_at_most) {
  PairingRules p;
  p.allow(true);
  p.failed(), p.failed(), p.succeeded(), p.failed(), p.failed();
  CHECK(!p.newAddressDue(1000));                       // not in a row
  p.failed();
  CHECK(p.newAddressDue(1000));
  p.addressChanged(1000);
  CHECK(!p.newAddressDue(1000));
  p.failed(), p.failed(), p.failed(), p.failed();
  CHECK(!p.newAddressDue(1000 + 599999));
  CHECK(p.newAddressDue(1000 + 600000));
}

TEST(R_DEV_3_development_image_is_not_found_by_the_app) {
  const auto n = [](std::string_view s) { return s; };
  CHECK(n(kTest.name).substr(0, 14) != "Ideas Recorder");
  CHECK(n(kTest.bonjourType) != "_ideas");
  CHECK(kTest.service != kPublic.service);
  for (int i = 0; i < 6; i++)
    for (int k = 0; k < 6; k++)
      CHECK(characteristicNumber(kTest, platform::Characteristic(i)) != characteristicNumber(kPublic, platform::Characteristic(k)));
  CHECK_EQ(announcedName(kTest, "Ideas Recorder A1B2C3"), std::string("RecDev A1B2C3"));
  CHECK_EQ(announcedName(kTest, "Other"), std::string("RecDev Other"));
}
TEST(R_DEV_3_release_image_uses_the_names_of_the_contract) {   // X-DISC-1, X-DISC-2, X-BLE-1, X-BLE-2, X-EXT-1
  const auto text = [](const std::array<uint8_t, 16>& v) {
    std::string s;
    char b[3];
    for (size_t i = 0; i < 16; i++) {
      if (i == 4 || i == 6 || i == 8 || i == 10) s += '-';
      std::snprintf(b, sizeof b, "%02X", v[i]), s += b;
    }
    return s;
  };
  CHECK_EQ(text(kPublic.service), std::string("C3CFF7A9-DCF0-401E-869A-E3E898F3E5E6"));
  const char* first[] = {"C3CFF7AA", "C3CFF7AB", "C3CFF7AC", "C3CFF7AD", "C3CFF7AE", "C3CFF7AF"};
  for (int i = 0; i < 6; i++)
    CHECK_EQ(text(characteristicNumber(kPublic, platform::Characteristic(i))), std::string(first[i]) + "-DCF0-401E-869A-E3E898F3E5E6");
  CHECK_EQ(announcedName(kPublic, "Ideas Recorder A1B2C3"), std::string("Ideas Recorder A1B2C3"));
  CHECK_EQ(announcedName(kPublic, ""), std::string("Ideas Recorder"));
  CHECK_EQ(std::string(kPublic.bonjourType), std::string("_ideas"));
}

TEST(R_CON_2_join_reasons) {
  using platform::Join;
  { JoinAttempt j; CHECK(j.failed(202)); CHECK(!j.failed(15)); CHECK_EQ(j.result(), Join::Refused); }
  { JoinAttempt j; CHECK(j.failed(201)); CHECK(!j.failed(201)); CHECK_EQ(j.result(), Join::NotFound); }
  { JoinAttempt j; for (int i = 0; i < 9; i++) CHECK(j.failed(203)); CHECK_EQ(j.late(), Join::Error); }
  { JoinAttempt j; CHECK_EQ(j.late(), Join::NoAnswer); }
  { JoinAttempt j; CHECK(j.failed(203)); j.linked(); CHECK_EQ(j.late(), Join::NoAnswer); }   // joined, no address
  CHECK(kJoinLimitMs <= 14000 && kScanLimitMs <= 5000 && kTimeLimitMs <= 10000);
}

TEST(S7_03_button_edges_keep_order_and_time) {
  EdgeQueue q;
  q.begin(true, false), q.begin(false, false);
  q.seen(true, true, 10), q.seen(false, true, 12), q.seen(true, false, 90);
  platform::ButtonEdge e;
  CHECK(q.poll(e) && e.lower && e.down && e.ms == 10);
  CHECK(q.poll(e) && !e.lower && e.down && e.ms == 12);
  CHECK(q.poll(e) && e.lower && !e.down && e.ms == 90);
  CHECK(!q.poll(e));
}
TEST(P_25_a_press_inside_one_blocked_interrupt_is_kept) {
  EdgeQueue q;
  q.begin(true, false);
  q.seen(true, false, 50);                               // down and up again before the interrupt could run
  platform::ButtonEdge e;
  CHECK(q.poll(e) && e.down);
  CHECK(q.poll(e) && !e.down);
}
TEST(S7_04_button_held_at_start_is_reported_and_a_full_queue_is_harmless) {
  EdgeQueue q;
  q.begin(true, true);
  platform::ButtonEdge e;
  CHECK(q.poll(e) && e.lower && e.down && e.ms == 0);
  for (int i = 0; i < 1000; i++) q.seen(false, i % 2 == 0, i);
  int n = 0;
  int64_t last = -1;
  while (q.poll(e)) {
    CHECK(e.ms > last);
    last = e.ms, n++;
  }
  CHECK_EQ(n, 128);
}

TEST(R_DEV_1_command_lines) {
  LineReader r;
  std::string line, all;
  for (char c : std::string("\r\nTAP lower\r\n\nHEAP?\n") + std::string(300, 'x') + "\nOK\n")
    if (r.add(c, line)) all += line + "|";
  CHECK_EQ(all, std::string("TAP lower|HEAP?|OK|"));
}
TEST(S1_09_release_log_shows_only_categories) {          // spec 6.6
  CHECK_EQ(category("[Card] slow write 120 ms"), std::string_view("[Card]"));
  CHECK_EQ(category("[Note 7] text"), std::string_view(""));
  CHECK_EQ(category("My private note"), std::string_view(""));
  CHECK_EQ(category(""), std::string_view(""));
  CHECK_EQ(category("[]"), std::string_view(""));
  CHECK_EQ(category("["), std::string_view(""));
}
