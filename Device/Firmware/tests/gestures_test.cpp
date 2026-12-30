#include <string>
#include "core/input/gestures.h"
#include "tests/check.h"
using namespace input;

namespace {
struct Edge { Button b; bool down; int64_t ms; };
constexpr Button S = Button::Select, W = Button::Switch;

std::string run(std::initializer_list<Edge> edges, Taps select = Taps::Wait, Taps sw = Taps::Immediate) {
  Recognizer r;
  r.setTaps(S, select), r.setTaps(W, sw);
  std::string out;
  auto drain = [&] {
    Gesture g;
    while (r.poll(g)) {
      static const char* names[] = {"press", "double", "hold", "end", "both", "bothlong"};
      out += std::string(out.empty() ? "" : " ") + (g.kind >= Kind::BothShort ? "" : g.button == S ? "S:" : "W:") + names[int(g.kind)] + "@" + std::to_string(g.at);
    }
  };
  auto advance = [&](int64_t to) { while (r.due() <= to) { r.tick(r.due()); drain(); } };
  for (const Edge& e : edges) { advance(e.ms); r.edge(e.b, e.down, e.ms); drain(); }
  advance(100000);
  return out;
}
}  // namespace

// AC-UI-2, spec 3.2
TEST(AC_UI_2_press_and_hold_limits) {
  CHECK_EQ(run({{S, true, 1000}, {S, false, 1300}}), std::string("S:press@1660"));
  CHECK_EQ(run({{S, true, 1000}, {S, false, 1319}}), std::string("S:press@1679"));
  CHECK_EQ(run({{S, true, 1000}, {S, false, 1320}}), std::string("S:hold@1320 S:end@1320"));
  CHECK_EQ(run({{S, true, 1000}, {S, false, 1340}}), std::string("S:hold@1320 S:end@1340"));
}
TEST(AC_UI_2_double_tap_limits) {
  CHECK_EQ(run({{S, true, 1000}, {S, false, 1080}, {S, true, 1420}, {S, false, 1500}}), std::string("S:double@1500"));
  CHECK_EQ(run({{S, true, 1000}, {S, false, 1080}, {S, true, 1460}, {S, false, 1540}}), std::string("S:press@1440 S:press@1900"));
  CHECK_EQ(run({{W, true, 1000}, {W, false, 1080}, {W, true, 1310}, {W, false, 1390}}), std::string("W:press@1080 W:double@1390"));
  CHECK_EQ(run({{W, true, 1000}, {W, false, 1080}, {W, true, 1350}, {W, false, 1430}}), std::string("W:press@1080 W:press@1430"));
}
TEST(AC_UI_2_double_tap_to_the_millisecond) {
  CHECK_EQ(run({{W, true, 1000}, {W, false, 1080}, {W, true, 1330}, {W, false, 1400}}), std::string("W:press@1080 W:double@1400"));
  CHECK_EQ(run({{W, true, 1000}, {W, false, 1080}, {W, true, 1331}, {W, false, 1400}}), std::string("W:press@1080 W:press@1400"));
  CHECK_EQ(run({{S, true, 1000}, {S, false, 1080}, {S, true, 1440}, {S, false, 1500}}), std::string("S:double@1500"));
  CHECK_EQ(run({{S, true, 1000}, {S, false, 1080}, {S, true, 1441}, {S, false, 1500}}), std::string("S:press@1440 S:press@1860"));
}
TEST(tap_then_hold_gives_both_in_order) {
  CHECK_EQ(run({{S, true, 1000}, {S, false, 1080}, {S, true, 1200}, {S, false, 2000}}), std::string("S:press@1520 S:hold@1520 S:end@2000"));
}
TEST(bounce_belongs_to_its_press) {
  CHECK_EQ(run({{S, true, 1000}, {S, false, 1004}, {S, true, 1009}, {S, false, 1100}, {S, true, 1101}, {S, false, 1139}}), std::string("S:press@1460"));
  // A real second press after the bounce time counts.
  CHECK_EQ(run({{S, true, 1000}, {S, false, 1100}, {S, true, 1141}, {S, false, 1200}}), std::string("S:double@1200"));
  // A press shorter than the bounce time still counts once.
  CHECK_EQ(run({{S, true, 1000}, {S, false, 1020}}, Taps::Immediate), std::string("S:press@1040"));
}
TEST(both_buttons_win) {
  CHECK_EQ(run({{S, true, 1000}, {W, true, 1030}, {S, false, 1500}, {W, false, 1510}}), std::string("both@1500"));
  CHECK_EQ(run({{S, true, 1000}, {W, true, 1030}, {W, false, 4230}, {S, false, 4300}}), std::string("bothlong@4030"));
  // An unrecognized tap before the chord does not act.
  CHECK_EQ(run({{S, true, 1000}, {S, false, 1080}, {S, true, 1200}, {W, true, 1210}, {S, false, 1500}, {W, false, 1520}}), std::string("both@1500"));
  // Switch during a recognized Select hold is a press of its own (Moments).
  CHECK_EQ(run({{S, true, 1000}, {W, true, 2000}, {W, false, 2080}, {S, false, 3000}}), std::string("S:hold@1320 W:press@2080 S:end@3000"));
}
TEST(reset_ignores_a_button_until_it_is_released) {
  Recognizer r; Gesture g;
  r.edge(S, true, 1000); r.reset(); r.tick(5000); r.edge(S, false, 5000);
  CHECK(!r.poll(g));
  r.edge(S, true, 6000); r.tick(6320);
  CHECK(r.poll(g) && g.kind == Kind::Hold);
}

// REQ-BTN-5: a press that acted at once and led to a screen where presses wait must not act there again.
TEST(REQ_BTN_5_one_press_acts_once_when_the_rule_changes) {
  Recognizer r;
  Gesture g;
  int presses = 0;
  const auto drain = [&](Taps then) { while (r.poll(g)) presses += g.kind == Kind::Press, r.setTaps(S, then); };
  r.setTaps(S, Taps::Immediate);
  r.edge(S, true, 1000), r.edge(S, false, 1080), drain(Taps::Wait);
  r.tick(2000), drain(Taps::Wait);
  CHECK_EQ(presses, 1);
  // The other way round: a press held back is still delivered.
  r.edge(S, true, 3000), r.edge(S, false, 3080), r.setTaps(S, Taps::Immediate), r.tick(4000), drain(Taps::Wait);
  CHECK_EQ(presses, 2);
}
// Spec 3.3: a double-tap that stops playback, radio or a recording stops it and does nothing more.
TEST(REQ_BTN_5_the_second_tap_after_an_end_is_absorbed) {
  for (const int64_t second : {1300, 1440, 1441}) {
    Recognizer r;
    Gesture g;
    int seen = 0;
    r.setTaps(S, Taps::Single);
    r.edge(S, true, 1000), r.edge(S, false, 1080);
    while (r.poll(g)) seen++, r.absorb(S), r.setTaps(S, Taps::Immediate);
    r.edge(S, true, second), r.edge(S, false, second + 80), r.tick(5000);
    while (r.poll(g)) seen++;
    CHECK_EQ(seen, second <= 1440 ? 1 : 2);
  }
}
