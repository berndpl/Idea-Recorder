// The recorder on real threads with a card that pauses and fails. Every sample can be told by its position.
#include "services/recorder.h"

#include "core/power/battery.h"
#include "tests/check.h"
#include "tests/support/audio_fakes.h"

using services::Recorder;
using End = Recorder::End;
using Result = Recorder::Result;
using State = Recorder::State;

namespace {
struct Rig {
  explicit Rig(double speed) : board(speed), library(board), speaker(board, library), recorder(board, library, speaker) {
    board.time.setUtc(1800000000);
    CHECK(speaker.begin() && recorder.begin([this] { changes++; }));
  }
  ~Rig() {
    board.off();
    CHECK(!board.sound.overlap && !board.sound.cut);
  }
  bool capturing() { return fake::eventually([&] { return recorder.progress().state == State::Recording; }); }
  bool recorded(uint32_t ms) { return fake::eventually([&] { return recorder.progress().ms >= ms || recorder.progress().state == State::Idle; }); }
  Recorder::Outcome outcome() {
    std::optional<Recorder::Outcome> o;
    CHECK(fake::eventually([&] { return (o = recorder.takeOutcome()).has_value(); }, 100));
    CHECK(recorder.progress().state == State::Idle);
    return o.value_or(Recorder::Outcome{});
  }
  // Every kept sample is the right one, from the first after the chime to the last before the end.
  void exact(const Recorder::Outcome& o) {
    CHECK_EQ(uint32_t(library.wrong), 0u);
    CHECK_EQ(o.lost, 0u);
    CHECK_EQ(o.samples, uint32_t(library.appended));
    CHECK_EQ(o.samples, uint32_t(board.sound.given));
    CHECK_EQ(o.note.samples, o.samples);
  }
  std::atomic<int> changes{0};
  fake::Board board;
  fake::Library library;
  services::Speaker speaker;
  Recorder recorder;
};
}  // namespace

TEST(SC_2_recording_is_sample_exact_while_the_card_pauses) {
  Rig r(10);
  r.library.beginMs = 700;
  r.library.pauses = {{8000, 500}, {40000, 500}, {100000, 2000}, {200000, 500}, {290000, 2000}, {340000, 500}};
  CHECK(r.recorder.start(true) == Recorder::Refusal::None);
  CHECK(r.recorder.start(false) == Recorder::Refusal::Busy);
  CHECK(r.capturing());
  CHECK(r.recorded(25000));
  const int64_t released = r.board.time.ms();
  r.recorder.stop(End::Released);
  r.recorder.stop(End::Pressed);                   // too late to change the reason
  const auto o = r.outcome();
  CHECK(o.result == Result::Saved && o.end == End::Released);
  CHECK(o.note.number == 1 && o.note.created == 1800000000);
  r.exact(o);
  CHECK(o.samples >= 25000 * 16 && released > 0);
  CHECK(o.note.wave[0] >= 13 && o.note.wave[47] >= 13);
  // REQ-REC-3: at no time is more than 5 s of sound missing from the valid file, card pauses included.
  uint32_t before = 0;
  double at = r.library.checkpoints.empty() ? 0 : r.library.checkpoints[0].us;
  for (const auto& c : r.library.checkpoints) {
    CHECK(c.samples - before <= 5 * 16000 && c.us - at <= 5e6);
    before = c.samples, at = c.us;
  }
  CHECK(o.samples - before <= 5 * 16000);
  CHECK(r.changes >= 3);
}
TEST(AC_REC_2_chime_is_not_in_the_recording) {
  // The microphone hears whatever the speaker plays. A sample that heard it would be counted as wrong.
  Rig r(5);
  for (int round = 0; round < 3; round++) {
    CHECK(r.recorder.start(false) == Recorder::Refusal::None);
    CHECK(r.capturing());
    r.speaker.cue(sound::Cue::SyncDone);
    CHECK(r.recorded(2200));
    r.recorder.stop(End::Pressed);
    const auto o = r.outcome();
    CHECK(o.result == Result::Saved);
    r.exact(o);
  }
  CHECK(r.board.sound.inputs == 3 && r.board.sound.opened >= 3);
}
TEST(AC_REC_5_recording_stops_by_itself_after_60_minutes) {
  // Held or not makes no difference to the limit; the hour is recorded once each way.
  for (bool held : {true, false}) {
    Rig r(200);
    r.board.sound.follow = &r.library.appended;    // no waiting, but never faster than the card
    CHECK(r.recorder.start(held) == Recorder::Refusal::None);
    const auto o = r.outcome();
    CHECK(o.result == Result::Saved && o.end == End::Limit);
    CHECK_EQ(o.samples, 60u * 60 * 16000);
    r.exact(o);
    r.recorder.stop(End::Released);                // letting go afterwards does nothing
    CHECK(!r.recorder.takeOutcome() && r.library.notes.size() == 1);
    CHECK(r.library.checkpoints.back().samples >= 60u * 60 * 16000 - 5 * 16000);
  }
}
TEST(AC_REC_6_moments_in_both_recording_modes) {
  Rig r(10);
  CHECK(r.recorder.start(true) == Recorder::Refusal::None);
  CHECK_EQ(r.recorder.moment(r.board.time.ms()), 0u);              // during the chime
  CHECK(r.capturing());
  const int64_t t0 = r.board.time.ms() - int64_t(r.recorder.progress().ms);
  // Presses carry the time at which they happened, so only their distance matters here.
  const int64_t first = t0 + 1000;
  CHECK_EQ(r.recorder.moment(first), 1u);
  CHECK_EQ(r.recorder.moment(first + 100), 0u);
  CHECK_EQ(r.recorder.moment(first + 1000), 2u);
  CHECK_EQ(r.recorder.progress().moments, 2u);
  CHECK(r.recorded(2500));
  r.recorder.stop(End::Released);
  CHECK(r.outcome().result == Result::Saved);
  CHECK_EQ(r.library.moments.size(), size_t(2));
  CHECK(r.library.moments[1] - r.library.moments[0] == 1000 && r.library.moments[0] >= 800 && r.library.moments[0] <= 1200);
  // A new recording starts with an empty marker list.
  CHECK(r.recorder.start(false) == Recorder::Refusal::None);
  CHECK(r.capturing());
  CHECK(r.recorded(2500));
  CHECK_EQ(r.recorder.moment(r.board.time.ms()), 1u);
  r.recorder.stop(End::Pressed);
  CHECK(r.outcome().result == Result::Saved && r.library.moments.size() == 1);
}
TEST(AC_REC_4_short_or_silent_recordings_leave_nothing) {
  Rig r(10);
  CHECK(r.recorder.start(true) == Recorder::Refusal::None);
  CHECK(r.capturing());
  r.recorder.stop(End::Released);
  auto o = r.outcome();
  CHECK(o.result == Result::NoAudio && o.note.number == 0 && r.library.discarded == 1);
  r.board.sound.quiet = true;
  CHECK(r.recorder.start(true) == Recorder::Refusal::None);
  CHECK(r.recorded(5000));
  r.recorder.stop(End::Released);
  o = r.outcome();
  CHECK(o.result == Result::NoAudio && r.library.discarded == 2 && r.library.notes.empty());
  r.board.sound.quiet = false;
  CHECK(r.recorder.start(true) == Recorder::Refusal::None);        // let go while the chime plays
  r.recorder.stop(End::Released);
  o = r.outcome();
  CHECK(o.result == Result::NoAudio && o.samples == 0 && r.board.sound.inputs == 2 && r.library.discarded == 3);
}
TEST(REQ_REC_2_recording_is_refused_without_room_card_or_battery) {
  Rig r(20);
  r.library.free = 9'999'999;
  CHECK(r.recorder.start(true) == Recorder::Refusal::StorageFull);
  r.library.free = 1ull << 30;
  r.library.card = services::CardState::Missing;
  CHECK(r.recorder.start(true) == Recorder::Refusal::NoCard);
  r.library.card = services::CardState::ReadOnly;
  CHECK(r.recorder.start(true) == Recorder::Refusal::ReadOnly);
  r.library.card = services::CardState::Ready;
  r.board.battery.millivolts = power::kSafeRecordingMillivolts - 1;
  CHECK(r.recorder.start(true) == Recorder::Refusal::BatteryLow);
  CHECK(r.recorder.progress().state == State::Idle && r.board.sound.opened == 0 && !r.recorder.takeOutcome());
}
TEST(REQ_REC_4_nearly_full_card_ends_the_recording_normally) {
  Rig r(20);
  r.library.free = 10'000'000;
  r.board.sound.follow = &r.library.appended;
  CHECK(r.recorder.start(false) == Recorder::Refusal::None);
  const auto o = r.outcome();
  CHECK(o.result == Result::Saved && o.end == End::NearlyFull);
  r.exact(o);
  CHECK(o.samples > 3'990'000 && o.samples < 4'080'000);   // 8 MB, and at most 4 s that were already on their way
}
TEST(REQ_REC_11_low_battery_ends_the_recording_and_saves_it) {
  Rig r(10);
  CHECK(r.recorder.start(false) == Recorder::Refusal::None);
  CHECK(r.recorded(3000));
  r.board.battery.millivolts = power::kSafeRecordingMillivolts - 1;
  const auto o = r.outcome();
  CHECK(o.result == Result::Saved && o.end == End::BatteryLow && o.samples <= 16 * 16000);
  r.exact(o);
}
TEST(AC_REC_10_microphone_error_keeps_what_was_heard) {
  Rig r(20);
  r.board.sound.failReadAt = 50000;
  CHECK(r.recorder.start(true) == Recorder::Refusal::None);
  CHECK(r.capturing());
  r.recorder.moment(r.board.time.ms() + 100);
  auto o = r.outcome();
  CHECK(o.result == Result::Failed && o.end == End::MicrophoneError);
  CHECK(o.note.number == 1 && o.samples >= 50000 && r.library.moments.empty());
  r.exact(o);
  r.board.sound.failInput = true;
  CHECK(r.recorder.start(true) == Recorder::Refusal::None);
  o = r.outcome();
  CHECK(o.result == Result::Failed && o.end == End::MicrophoneError && o.note.number == 0 && r.library.discarded == 1);
}
TEST(AC_REC_10_card_errors_keep_the_readable_part_and_end_at_once) {
  for (int kind = 0; kind < 5; kind++) {
    Rig r(20);
    if (kind == 0) r.library.failAppendAt = 60000;
    if (kind == 1) r.library.failCheckpointAt = 80000;
    if (kind == 2) r.library.failFinish = true;
    if (kind == 3) r.library.failBegin = true;
    if (kind == 4) r.library.failAppendAt = 60000, r.library.failFailed = true;       // the card is gone
    CHECK(r.recorder.start(false) == Recorder::Refusal::None);
    if (kind == 2) { CHECK(r.recorded(3000)); r.recorder.stop(End::Pressed); }
    const auto o = r.outcome();
    CHECK(o.result == Result::Failed);
    CHECK(o.end == (kind == 2 ? End::Pressed : End::CardError));
    CHECK_EQ(o.note.number, kind < 3 ? 1u : 0u);
    CHECK(kind == 3 ? o.samples == 0 : o.samples > 40000);
    CHECK_EQ(uint32_t(r.library.wrong), 0u);
    r.library.failAppendAt = r.library.failCheckpointAt = ~0u;                         // and it works again
    r.library.failFinish = r.library.failBegin = false;
    CHECK(r.recorder.start(false) == Recorder::Refusal::None);
    CHECK(r.recorded(2500));
    r.recorder.stop(End::Pressed);
    CHECK(r.outcome().result == Result::Saved);
  }
}
TEST(write_error_on_a_full_card_is_reported_as_storage_full) {
  Rig r(20);
  r.library.failAppendAt = 20000, r.library.failsAsFull = true;
  CHECK(r.recorder.start(false) == Recorder::Refusal::None);
  const auto o = r.outcome();
  CHECK(o.result == Result::StorageFull && o.note.number == 1);
}
TEST(lost_samples_are_counted) {
  Rig r(20);
  r.library.pauses = {{30000, 14000}};             // longer than any ring can bridge
  r.board.sound.lostSamples = 7;
  CHECK(r.recorder.start(false) == Recorder::Refusal::None);
  CHECK(r.recorded(20000));
  r.recorder.stop(End::Pressed);
  const auto o = r.outcome();
  CHECK(o.result == Result::Saved && o.lost > 7);
  CHECK_EQ(o.samples + o.lost - 7, uint32_t(r.board.sound.given));
}
TEST(recorder_does_not_start_without_memory) {
  fake::Board board;
  fake::Library library(board);
  services::Speaker speaker(board, library);
  Recorder recorder(board, library, speaker);
  board.room = 100000;
  CHECK(!recorder.begin());
  CHECK(recorder.start(true) == Recorder::Refusal::Busy);
  board.off();
}
