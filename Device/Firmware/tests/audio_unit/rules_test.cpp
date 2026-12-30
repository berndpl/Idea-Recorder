#include "core/sound/rules.h"

#include "tests/check.h"

using sound::Cue;

TEST(REQ_SND_3_nothing_sounds_while_recording) {
  for (int c = 0; c < sound::kCues; c++) CHECK(!sound::plays(Cue(c), {}, true));
}
TEST(sounds_are_muted_by_their_own_setting_only) {
  sound::Choices c;
  for (int i = 0; i < sound::kCues; i++) CHECK(sound::plays(Cue(i), c, false));
  c.keys = false;
  for (int i = 0; i < sound::kCues; i++)
    CHECK_EQ(sound::plays(Cue(i), c, false), i <= int(Cue::RecordingEnds) || (i >= int(Cue::Volume20) && i <= int(Cue::Volume100)));
  c.keys = true, c.recordingSounds = false;
  for (int i = 0; i < sound::kCues; i++) CHECK_EQ(sound::plays(Cue(i), c, false), i > int(Cue::RecordingEnds));
}
TEST(steps_back_and_deleting_have_their_own_sound) {
  using sound::Step;
  CHECK(sound::cueFor(Step::Forward) == Cue::Select && sound::cueFor(Step::Next) == Cue::Switch);
  CHECK(sound::cueFor(Step::Back) == Cue::Back && sound::cueFor(Step::Undo) == Cue::Back);
  CHECK(sound::cueFor(Step::Delete) == Cue::Deleted);
  CHECK(sound::cueFor(Step::SettingsHeld) == Cue::SettingsHeld && sound::cueFor(Step::HomeHeld) == Cue::HomeHeld);
}
TEST(computer_sounds_after_300_ms_steady) {
  sound::ComputerWatch w;
  CHECK(!w.update(false, 0));
  CHECK(!w.update(true, 1000) && !w.update(true, 1299));
  CHECK(w.update(true, 1300) == Cue::ComputerAttached);
  CHECK(!w.update(true, 5000));
  CHECK(!w.update(false, 6000) && !w.update(true, 6100) && !w.update(true, 7000));   // a loose plug
  CHECK(!w.update(false, 8000));
  CHECK(w.update(false, 8300) == Cue::ComputerDetached);
  sound::ComputerWatch attached;       // found at the start: nothing happened
  CHECK(!attached.update(true, 0) && !attached.update(true, 1000));
}
TEST(sync_sounds_4_s_after_the_last_activity_if_something_moved) {
  sound::SyncWatch w;
  w.activity(false, 1000);
  CHECK(!w.update(9000));
  w.activity(true, 10000), w.activity(false, 12000);
  CHECK(!w.update(15999));
  CHECK(w.update(16000) == Cue::SyncDone);
  CHECK(!w.update(30000));
}
