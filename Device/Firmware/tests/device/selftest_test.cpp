// The self-test of docs/DEPLOY.md with every part working, and with each part failing alone (rubric S8-04).
#include "core/model/settings.h"
#include "tests/check.h"
#include "tests/device/kit.h"

namespace {
struct Outcome { std::string failed, done; int results = 0; uint64_t written = 0; std::vector<gfx::Canvas> pages; };

Outcome run(const std::string& broken, bool no = false, int notes = 0) {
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
    k.d.run(3000);                                   // a person reads first
    const bool lower = asked == 0 || no;
    asked = -1;                                      // the next question may come during the press
    k.d.press(lower);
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
TEST(S8_04_selftest_sees_notes_and_leaves_them_alone) {
  const Outcome o = run("", false, 3);
  CHECK_EQ(o.done, std::string("[Test] DONE pass=12 fail=0 card=files"));
  CHECK_EQ(o.written, 0u);
}
TEST(S8_04_selftest_names_the_part_that_fails) {
  for (const char* part : {"memory", "buttons", "power", "battery", "clock", "card", "microphone", "speaker", "wifi", "bluetooth"}) {
    const Outcome o = run(part);
    CHECK_EQ(o.failed, std::string(part) + " ");
    CHECK_EQ(o.results, 12);
    CHECK_EQ(o.written, 0u);
  }
  CHECK_EQ(run("screen").failed, std::string("screen "));
}
TEST(S8_04_selftest_believes_the_person) {
  CHECK_EQ(run("", true).failed, std::string("screen buttons light speaker "));
}
