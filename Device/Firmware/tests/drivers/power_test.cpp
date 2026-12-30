// Battery hold, rails, sleep and wake. Expected order from docs/HARDWARE-FACTS.md 5, 17 and 19.
#include <memory>

#include "boards/waveshare_154/hold.h"
#include "boards/waveshare_154/logic/battery.h"
#include "boards/waveshare_154/logic/panel.h"
#include "boards/waveshare_154/logic/rails.h"
#include "boards/waveshare_154/logic/sound.h"
#include "boards/waveshare_154/logic/start.h"
#include "tests/check.h"
#include "tests/drivers/board_model.h"

using namespace w154;

namespace {
model::Board* g_board;      // the hold sequence is C and takes plain functions
constexpr w154_pin_ops kPins = {[](int p, int high) { g_board->level(p, high); }, [](int p) { g_board->output(p); },
                                [](int p) { g_board->hold(p, true); }};
void keepOn(model::Board& b) {
  g_board = &b;
  w154_keep_battery_on(&kPins);
}
void start(model::Board& b) {
  keepOn(b);
  b.mustStayOn();
  powerUp(b);
}
std::array<uint8_t, 5000> plain(uint8_t v) {
  std::array<uint8_t, 5000> p;
  p.fill(v);
  return p;
}
}  // namespace

TEST(R_PWR_8_hold_goes_high_without_a_low_pulse) {
  model::Board b;
  b.lowerPressed = true;    // the finger that switched the board on
  int lowOutputs = 0;
  g_board = &b;
  static int* count;
  count = &lowOutputs;
  const w154_pin_ops watched = {
      [](int p, int high) { g_board->level(p, high); },
      [](int p) { g_board->output(p); if (!g_board->high(p)) ++*count; },
      [](int p) { g_board->hold(p, true); }};
  w154_keep_battery_on(&watched);
  CHECK_EQ(lowOutputs, 0);
  CHECK(b.high(17) && b.held(17));
  b.mustStayOn();
  b.lowerPressed = false;
  b.sleepMs(1);
  CHECK(b.alive());
}

TEST(R_PWR_8_hold_survives_sleep_timer_wake_button_wake_and_crash) {
  for (int how = 0; how < 3; how++) {
    model::Board b;
    b.lowerPressed = true;
    start(b);
    b.lowerPressed = false;
    auto panel = std::make_unique<PanelDriver>(b);
    auto sound = std::make_unique<SoundDriver>(b);
    CHECK(panel->show(plain(0x0F).data(), true));
    int waitMs = 0;
    CHECK(sound->openOutput(24000, waitMs));
    for (int round = 0; round < 20; round++) {       // AC-PWR-8: 20 wakes in a row, no button
      if (how < 2) {
        sound->off();
        panel->sleep();
        powerDown(b);
      } else {
        b.sleepMs(3000);                             // a crash: nothing was prepared
      }
      b.coreReset();
      b.lowerPressed = how == 1;
      start(b);
      b.lowerPressed = false;
      panel = std::make_unique<PanelDriver>(b);
      sound = std::make_unique<SoundDriver>(b);
      CHECK(panel->show(plain(uint8_t(round)).data(), false));
      CHECK_EQ(int(b.glass[4999]), round);
    }
    CHECK(b.alive());
    CHECK_EQ(b.faults(), "");
  }
}

TEST(S7_06_power_up_order_and_settle_times) {
  model::Board b;
  keepOn(b);
  CHECK(!b.high(46) && b.high(6) && b.high(42));     // rails still off
  powerUp(b);
  CHECK(!b.high(6) && !b.high(42));
  CHECK(b.high(9) && b.high(11));                    // reset and select idle high once the panel has power
  CHECK(!b.high(45) && !b.high(46));
  CHECK_EQ(b.now(), 10 + 20);                        // 19.1 steps 4 and 5
  CHECK_EQ(b.faults(), "");
}

TEST(S7_06_pins_are_safe_before_a_rail_goes_off) {
  {
    model::Board b;
    start(b);
    PanelDriver panel(b);
    SoundDriver sound(b);
    CHECK(panel.show(plain(0).data(), true));
    CHECK(sound.openInput());
    sound.off();
    panel.sleep();
    powerDown(b);
    CHECK(b.high(6));
    CHECK(b.high(42) && !b.high(46));
    for (int p : {14, 15, 38, 45, 9, 10, 11, 12, 13}) CHECK(!b.high(p));
    CHECK(b.held(17));
    CHECK_EQ(b.faults(), "");
  }
}

TEST(S7_04_the_model_notices_mistakes) {             // the checks above are worth nothing if this passes silently
  { model::Board b; keepOn(b); b.mustStayOn(); b.hold(17, false); b.coreReset(); CHECK(!b.alive()); }
  { model::Board b; uint8_t v; CHECK(!b.i2cRead(0x51, 0, &v, 1)); CHECK(b.faults().find("I2C without") == 0); }
  { model::Board b; b.level(9, true); b.output(9); CHECK(b.faults().find("panel fed") == 0); }
  { model::Board b; b.input(19); CHECK(b.faults().find("USB") == 0); }
}

TEST(S7_06_sleep_only_after_the_wake_button_is_up_for_50_ms) {
  model::Board b;
  CHECK(wakeButtonReleased(b));
  CHECK_EQ(b.now(), 50);
  b.lowerPressed = true;
  CHECK(!wakeButtonReleased(b));
  b.lowerPressed = false, b.upperPressed = true;     // the upper button does not wake the device (REQ-BTN-3)
  CHECK(wakeButtonReleased(b));
}

TEST(S7_06_a_stuck_button_is_noticed_only_after_30_seconds) {
  model::Board b;
  CHECK(waitForRelease(b));
  b.lowerPressed = true;
  const int64_t t = b.now();
  CHECK(!waitForRelease(b));
  CHECK(b.now() - t >= 30000 && b.now() - t < 31000);
}

TEST(R_DEV_2_crash_loop_leads_to_the_minimal_state_and_out_again) {
  CrashMemory m = {0xDEADBEEF, 0x12345678};          // random after power-on
  CHECK(!minimalStart(m, false));
  CHECK(!minimalStart(m, true));
  CHECK(!minimalStart(m, true));
  CHECK(minimalStart(m, true));                      // third crash in a row
  CHECK(!minimalStart(m, false));                    // a button or timer start tries again
  CHECK(minimalStart(m, true));                      // still broken: straight back
  CHECK(!minimalStart(m, false));
  goodStart(m);
  CHECK(!minimalStart(m, true));
  CHECK(!minimalStart(m, true));
  CHECK(minimalStart(m, true));
}
TEST(R_DEV_2_a_broken_counter_never_blocks_the_start) {
  CrashMemory m = {5, 0};
  CHECK(!minimalStart(m, false));
  CrashMemory zero = {0, 0};
  CHECK(!minimalStart(zero, true));
}

TEST(R_PWR_3_wake_causes) {
  using platform::Wake;
  CHECK_EQ(wakeCause(Reset::DeepSleep, true), Wake::Button);
  CHECK_EQ(wakeCause(Reset::DeepSleep, false), Wake::Timer);
  CHECK_EQ(wakeCause(Reset::PowerOn, true), Wake::PowerOn);
  CHECK_EQ(wakeCause(Reset::Software, false), Wake::Restart);
  CHECK_EQ(wakeCause(Reset::Crash, false), Wake::Crash);
}

TEST(R_DEV_1_a_development_image_always_wakes_within_two_minutes) {
  for (int64_t wanted : {-1, 0, 1, 99, 100, 101, 3600, 86400}) {
    const int64_t s = sleepSeconds(wanted, true);
    CHECK(s > 0 && s < 120);
    CHECK(wanted <= 0 || s <= wanted);
  }
}
TEST(R_DEV_1_a_development_image_stays_awake_for_twenty_seconds) {
  for (int64_t now : {0, 1, 700, 19999, 20000, 50000}) {
    CHECK(now + awakeMs(now, true) >= 20000);
    CHECK_EQ(awakeMs(now, false), int64_t(0));
  }
  CHECK_EQ(awakeMs(20000, true), int64_t(0));
}
TEST(R_DEV_1_a_release_image_sleeps_as_asked) {
  CHECK_EQ(sleepSeconds(3600, false), int64_t(3600));
  CHECK_EQ(sleepSeconds(0, false), int64_t(0));
  CHECK_EQ(sleepSeconds(-5, false), int64_t(0));
}

TEST(S7_03_battery_voltage) {
  int calm[] = {2000, 2001, 1999, 2000, 2000, 2002, 1998, 2000};
  CHECK_EQ(cellMillivolts(calm, 8), 4000);            // divider 200k / 200k
  int spike[] = {1900, 1900, 0, 1900, 1900, 3000, 1900, 1900};
  CHECK_EQ(cellMillivolts(spike, 8), 3800);
  int none[] = {0, 0, 0, 0, 5, 5, 5, 5};
  CHECK_EQ(cellMillivolts(none, 8), 0);
  int over[] = {2300, 2300, 2300, 2300};
  CHECK_EQ(cellMillivolts(over, 4), 0);
  CHECK_EQ(cellMillivolts(calm, 0), 0);
}
