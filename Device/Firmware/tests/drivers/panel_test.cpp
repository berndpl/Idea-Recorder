// The panel against its model. The command lists are typed from docs/HARDWARE-FACTS.md 8.4.
#include "boards/waveshare_154/hold.h"
#include "boards/waveshare_154/logic/panel.h"
#include "boards/waveshare_154/logic/rails.h"
#include "tests/check.h"
#include "tests/drivers/board_model.h"

using namespace w154;

namespace {
using Log = std::vector<std::pair<uint8_t, std::vector<uint8_t>>>;
using Picture = std::array<uint8_t, 5000>;
Picture noise(uint32_t seed) {
  Picture p;
  for (auto& b : p) b = uint8_t((seed = seed * 1664525 + 1013904223) >> 24);
  return p;
}
const Log kInit = {{0x12, {}}, {0x01, {0xC7, 0x00, 0x00}}, {0x11, {0x03}}, {0x44, {0x00, 0x18}},
                   {0x45, {0x00, 0x00, 0xC7, 0x00}}, {0x3C, {0x05}}, {0x18, {0x80}}};
void append(Log& to, const Log& more) { to.insert(to.end(), more.begin(), more.end()); }
Log write(uint8_t bank, uint8_t first) { return {{0x4E, {0x00}}, {0x4F, {0x00, 0x00}}, {bank, {first}}}; }
}  // namespace

TEST(S7_03_panel_full_refresh_sequence) {
  model::Board b;
  powerUp(b);
  PanelDriver panel(b);
  const Picture p = noise(1);
  const int64_t from = b.now();
  CHECK(panel.show(p.data(), true));
  Log expected = kInit;
  append(expected, write(0x24, p[0]));
  append(expected, write(0x26, p[0]));
  append(expected, {{0x22, {0xF7}}, {0x20, {}}});
  CHECK(b.panelLog == expected);
  CHECK(b.glass == p);
  CHECK(b.now() - from >= 2510 && b.now() - from < 2700);
  CHECK_EQ(b.faults(), "");
}

TEST(S7_03_panel_partial_refresh_keeps_both_banks_in_line) {
  model::Board b;
  powerUp(b);
  PanelDriver panel(b);
  CHECK(panel.show(noise(1).data(), true));
  b.panelLog.clear();
  const Picture p = noise(2);
  const int64_t from = b.now();
  CHECK(panel.show(p.data(), false));
  Log expected = write(0x24, p[0]);
  append(expected, {{0x22, {0xFF}}, {0x20, {}}});
  append(expected, write(0x26, p[0]));
  append(expected, write(0x24, p[0]));
  CHECK(b.panelLog == expected);
  CHECK(b.now() - from < 500);
  for (uint32_t i = 3; i < 30; i++) {
    const Picture next = noise(i);
    CHECK(panel.show(next.data(), false));
    CHECK(b.glass == next);
  }
  CHECK_EQ(b.refreshes.size(), size_t(29));
  CHECK_EQ(b.faults(), "");
}

TEST(S7_03_panel_first_picture_after_power_loss_is_full) {
  model::Board b;
  powerUp(b);
  PanelDriver panel(b);
  const Picture p = noise(5);
  CHECK(panel.show(p.data(), false));
  CHECK(b.glass == p);
  CHECK(b.panelLog[b.panelLog.size() - 2].second == std::vector<uint8_t>{0xF7});
}

TEST(S7_06_panel_sleeps_after_use_and_wakes_only_by_reset) {
  model::Board b;
  powerUp(b);
  PanelDriver panel(b);
  CHECK(panel.show(noise(1).data(), true));
  panel.sleep();
  CHECK(b.panelLog.back() == Log::value_type(0x10, {0x01}));
  CHECK(b.read(8));                                 // BUSY stays high in its deep sleep
  const int64_t before = b.now();
  panel.sleep();                                    // no second command, no wait for BUSY
  CHECK_EQ(b.now(), before);
  const Picture p = noise(2);
  CHECK(panel.show(p.data(), false));               // the memory was kept: a partial refresh is allowed
  CHECK(b.glass == p);
  CHECK_EQ(b.faults(), "");
}

TEST(R_PWR_9_panel_always_busy_costs_one_bounded_wait) {
  model::Board b;
  powerUp(b);
  b.panelStuckFrom = 0;
  PanelDriver panel(b);
  int64_t t = b.now();
  CHECK(!panel.show(noise(1).data(), true));
  CHECK(b.now() - t <= 5000);
  t = b.now();
  CHECK(!panel.show(noise(1).data(), false));
  panel.sleep();
  CHECK_EQ(b.now(), t);                             // given up: no further wait
  CHECK(panel.dead());
}
TEST(R_PWR_9_panel_stuck_in_the_middle_of_a_refresh) {
  for (bool full : {true, false}) {
    model::Board b;
    powerUp(b);
    PanelDriver panel(b);
    CHECK(panel.show(noise(1).data(), true));
    b.panelStuckFrom = b.now() + 200;
    const int64_t t = b.now();
    CHECK(!panel.show(noise(2).data(), full));
    CHECK(b.now() - t >= 4990 && b.now() - t <= 5010);
    CHECK(panel.dead());
    const int64_t u = b.now();
    CHECK(!panel.show(noise(3).data(), full));
    CHECK_EQ(b.now(), u);
  }
}
TEST(S7_04_panel_missing_is_noticed) {
  model::Board b;
  powerUp(b);
  b.panelMissing = true;
  PanelDriver panel(b);
  const int64_t t = b.now();
  CHECK(!panel.show(noise(1).data(), true));
  CHECK(b.now() - t < 200);
  CHECK(panel.dead());
}
