// Codec and amplifier against their model. The register lists are typed from docs/HARDWARE-FACTS.md 9.2.
#include "boards/waveshare_154/logic/rails.h"
#include "boards/waveshare_154/logic/sound.h"
#include "tests/check.h"
#include "tests/drivers/board_model.h"

using namespace w154;

namespace {
using Log = std::vector<std::pair<int, int>>;
// Table A, B for the rate, C. The noise filter is written twice; the first write after power-up is lost.
Log opened(int clockDivider) {
  return {{0x44, 0x08},
          {0x01, 0x30}, {0x02, 0x00}, {0x03, 0x10}, {0x16, 0x24}, {0x04, 0x10}, {0x05, 0x00},
          {0x0B, 0x00}, {0x0C, 0x00}, {0x10, 0x1F}, {0x11, 0x7F}, {0x00, 0x80}, {0x01, 0x3F}, {0x06, 0x03},
          {0x13, 0x10}, {0x1B, 0x0A}, {0x1C, 0x6A}, {0x44, 0x08},
          {0x09, 0x0C}, {0x0A, 0x0C}, {0x02, 0x00}, {0x05, 0x00}, {0x03, 0x10}, {0x04, clockDivider}, {0x07, 0x00},
          {0x08, 0xFF}, {0x06, 0x03},
          {0x00, 0x80}, {0x01, 0x3F}, {0x09, 0x0C}, {0x0A, 0x0C}, {0x17, 0xBF}, {0x0E, 0x02}, {0x12, 0x00},
          {0x14, 0x1A}, {0x0D, 0x01}, {0x15, 0x40}, {0x37, 0x08}, {0x45, 0x00}, {0x16, 0x07}, {0x32, 0xBF}, {0x31, 0x00}};
}
const Log kStopped = {{0x32, 0x00}, {0x17, 0x00}, {0x0E, 0xFF}, {0x12, 0x02}, {0x14, 0x00}, {0x0D, 0xFA}, {0x15, 0x00},
                      {0x02, 0x10}, {0x00, 0x00}, {0x00, 0x1F}, {0x01, 0x30}, {0x01, 0x00}, {0x45, 0x00}, {0x0D, 0xFC},
                      {0x02, 0x00}};
// As the audio part does it: open, then wait without the lock.
bool play(SoundDriver& s, model::Board& b, int rate) {
  int waitMs = -1;
  const bool ok = s.openOutput(rate, waitMs);
  CHECK(waitMs >= 0 && waitMs <= 200);
  if (waitMs) b.sleepMs(waitMs);
  return ok;
}
}  // namespace

TEST(S7_03_codec_open_for_both_rates) {
  for (int rate : {16000, 24000}) {
    model::Board b;
    powerUp(b);
    SoundDriver s(b);
    const int64_t from = b.now();
    CHECK(play(s, b, rate));
    CHECK(b.codecLog == opened(rate == 16000 ? 0x20 : 0x10));
    CHECK_EQ(b.soundRate, rate);
    CHECK(b.high(46));
    CHECK(b.now() - b.amplifierLog.back().first >= 200);   // amplifier on, then 200 ms of silence, then sound
    CHECK(b.now() - from < 250);
    CHECK_EQ(b.faults(), "");
  }
}
TEST(S7_03_codec_stop_order) {
  model::Board b;
  powerUp(b);
  SoundDriver s(b);
  CHECK(play(s, b, 24000));
  b.codecLog.clear();
  const int64_t from = b.now();
  s.off();
  CHECK(b.codecLog == kStopped);
  CHECK(!b.amplifierLog.back().second);
  CHECK_EQ(b.amplifierLog.back().first, from);            // amplifier first
  CHECK(b.now() - from >= 100);
  CHECK_EQ(b.soundRate, 0);
  s.off();
  CHECK(b.codecLog == kStopped);                          // nothing left to do
  CHECK_EQ(b.faults(), "");
}
TEST(S7_03_second_sound_has_no_wait_and_quiet_switches_the_amplifier_off) {
  model::Board b;
  powerUp(b);
  SoundDriver s(b);
  CHECK(play(s, b, 24000));
  s.closeOutput();
  int64_t t = b.now();
  CHECK(play(s, b, 24000));
  CHECK_EQ(b.now(), t);
  s.rest();
  CHECK(b.high(46));                                      // still playing
  s.closeOutput();
  s.rest();
  CHECK(!b.high(46));
  t = b.now();
  CHECK(play(s, b, 24000));
  CHECK(b.now() - t >= 200);
}
TEST(S7_06_capture_wins_over_sound_and_keeps_the_amplifier_off) {
  model::Board b;
  powerUp(b);
  SoundDriver s(b);
  CHECK(play(s, b, 24000));
  CHECK(s.openInput());
  CHECK_EQ(b.soundRate, 16000);
  CHECK(!s.playing() && s.capturing() && !b.high(46));
  CHECK(!play(s, b, 24000));                            // one clock for both directions
  CHECK_EQ(b.soundRate, 16000);
  CHECK(play(s, b, 16000));
  CHECK(s.capturing());
  s.closeInput();
  CHECK(s.playing());
  CHECK_EQ(b.faults(), "");
}
TEST(S7_06_capture_after_a_sound_ends_the_amplifiers_linger) {
  model::Board b;
  powerUp(b);
  SoundDriver s(b);
  CHECK(play(s, b, 16000));
  s.closeOutput();
  CHECK(b.high(46));
  CHECK(s.openInput());
  CHECK(!b.high(46));                                     // its noise would be recorded (9.4)
}
TEST(S7_06_capture_does_not_wait_for_a_sound_that_is_starting) {
  model::Board b;
  powerUp(b);
  SoundDriver s(b);
  int waitMs = 0;
  CHECK(s.openOutput(16000, waitMs));
  CHECK_EQ(waitMs, 200);
  b.sleepMs(50);
  const int64_t from = b.now();
  CHECK(s.openInput());                                   // 50 ms into the wake-up silence
  CHECK_EQ(b.now(), from);
  s.closeOutput();
  CHECK(s.openOutput(16000, waitMs));
  CHECK_EQ(waitMs, 150);                                  // the amplifier is still waking for the next one
}
TEST(S7_04_codec_silent_wrong_or_failing) {
  {
    model::Board b;
    powerUp(b);
    CHECK(SoundDriver(b).present());
    b.codec = model::Mood::WrongIdentity;
    CHECK(!SoundDriver(b).present());
    b.codec = model::Mood::Silent;
    SoundDriver s(b);
    CHECK(!s.present() && !s.openInput() && !play(s, b, 16000));
    CHECK_EQ(b.soundRate, 0);
    CHECK(!b.high(46));
    CHECK(!s.playing() && !s.capturing());
    CHECK_EQ(b.faults(), "");
  }
  for (int writes = 0; writes < 42; writes++) {
    model::Board b;
    powerUp(b);
    b.codecDiesAfter = writes;
    SoundDriver s(b);
    CHECK(!play(s, b, 24000));
    CHECK(!b.high(46));
    CHECK_EQ(b.soundRate, 0);
    b.codecDiesAfter = -1;
    CHECK(play(s, b, 24000));                           // a later try starts from the beginning
    CHECK_EQ(b.faults(), "");
  }
}
