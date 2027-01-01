// The self-test of docs/DEPLOY.md with every part working, and with each part failing alone (rubric S8-04).
#include "core/model/settings.h"
#include "tests/check.h"
#include "tests/device/kit.h"

namespace {
struct Outcome { std::string failed, done; int results = 0; uint64_t written = 0; std::vector<gfx::Canvas> pages; };

Outcome run(const std::string& broken, bool no = false, int notes = 0, int readMs = 3000) {
  kit::Kit k(notes);
  k.selftest = true;
  k.d.computer = true, k.d.audio_.keep = false;
  k.d.wifi_.set({{"Harbour", "invented-password"}});
  if (!broken.empty()) CHECK(kit::breakPart(k.d, broken));
  Outcome o;
  int asked = -1;
  k.d.onLine = [&](std::string_view line) {
    if (line.starts_with("[Ask]")) asked = line.find("the lower button") == line.npos ? 1 : 0;
    if (line.starts_with("[Test] DONE")) { if (o.done.empty()) o.done = line; return; }
    if (!line.starts_with("[Test] ")) return;
    o.results++;
    const std::string s(line.substr(7));
    if (s.find(" FAIL ") != s.npos) o.failed += s.substr(0, s.find(' ')) + " ";
  };
  const auto stored = k.d.store_.values;
  k.d.powerOn();
  k.d.run(1500);
  k.ask("TIME 1908085260");
  for (int i = 0; i < 9000 && o.done.empty(); i++) {
    k.d.run(100);
    if (asked < 0) continue;
    k.d.run(readMs);                                 // a person reads first
    const bool lower = asked == 0 || no;
    asked = -1;                                      // the next question may come during the press
    k.d.press(!lower);                               // held in Down: the board's lower button is uppermost in the hand
  }
  for (const auto& s : k.d.panel_.log) o.pages.push_back(s.picture);
  o.written = k.d.card_.writes;
  CHECK(k.d.store_.values == stored);                // no setting is kept or changed
  return o;
}
}  // namespace

TEST(S8_04_selftest_passes_on_a_good_board) {
  const Outcome o = run("");
  CHECK_EQ(o.failed, std::string());
  CHECK_EQ(o.done, std::string("[Test] DONE pass=12 fail=0 card=empty"));
  CHECK_EQ(o.written, 0u);
  if (const char* out = std::getenv("SHOTS")) for (size_t i = 0; i < o.pages.size(); i++) kit::savePicture(o.pages[i], std::string(out) + "/selftest-" + std::to_string(i) + ".png");
}
TEST(S8_04_selftest_keeps_an_answer_given_while_the_page_still_refreshes) {
  CHECK_EQ(run("", false, 0, 200).failed, std::string());
}
TEST(S8_04_selftest_sees_notes_and_leaves_them_alone) {
  const Outcome o = run("", false, 3);
  CHECK_EQ(o.done, std::string("[Test] DONE pass=12 fail=0 card=files"));
  CHECK_EQ(o.written, 0u);
}
TEST(S8_04_selftest_names_the_part_that_fails) {
  for (const char* part : {"memory", "power", "battery", "clock", "card", "microphone", "speaker", "wifi", "bluetooth"}) {
    const Outcome o = run(part);
    CHECK_EQ(o.failed, std::string(part) + " ");
    CHECK_EQ(o.results, 12);
    CHECK_EQ(o.written, 0u);
  }
  CHECK_EQ(run("screen").failed, std::string("screen "));
  // Held in Down, the board's stuck lower button is the one that answers yes, so the questions cannot pass either.
  CHECK_EQ(run("buttons").failed, std::string("screen buttons light speaker "));
}
TEST(S8_04_selftest_is_turned_to_down_like_a_new_recorder) {
  const Outcome o = run("");
  CHECK(!o.pages.empty());
  gfx::Canvas upright;
  gfx::rotate(o.pages.back(), gfx::Turn::Half, upright);
  int top = 0, bottom = 0;                           // the title sits in the upper rows of what the person sees
  for (int y = 12; y < 30; y++)
    for (int x = 10; x < 120; x++) top += upright.black(x, y), bottom += o.pages.back().black(x, y);
  CHECK(top > 50);
  CHECK(bottom < top / 4);
}
TEST(S8_04_selftest_puts_button_words_beside_the_buttons) {
  const Outcome o = run("");
  int left = 0, right = 0;                           // the row of the upper button's word, as the person sees it
  for (const gfx::Canvas& page : o.pages) {
    if (page.black(100, 100)) continue;              // the all-black screen test
    gfx::Canvas upright;
    gfx::rotate(page, gfx::Turn::Half, upright);
    for (int y = 40; y < 56; y++)
      for (int x = 4; x < 196; x++)
        if (upright.black(x, y)) (x < 70 ? left : right)++;
  }
  CHECK(left > 0);
  CHECK_EQ(right, 0);
}
TEST(S8_04_selftest_believes_the_person) {
  CHECK_EQ(run("", true).failed, std::string("screen buttons light speaker "));
}
