// The speaker service on real threads, five times faster than life.
#include "services/speaker.h"

#include <cmath>

#include "tests/check.h"
#include "tests/support/audio_fakes.h"

using services::Playback;
using sound::Cue;

namespace {
struct Rig {
  explicit Rig(double speed = 5) : board(speed), library(board), speaker(board, library) { CHECK(speaker.begin()); }
  ~Rig() { board.off(); CHECK(!board.sound.overlap && !board.sound.cut); }
  bool silentAgain() { return fake::eventually([&] { return board.sound.opened > 0 && board.sound.opened == board.sound.closed; }); }
  bool finished() { return fake::eventually([&] { return speaker.playback() != Playback::Playing; }); }
  void note(uint32_t number, uint32_t samples) {
    const auto h = audio::wavHeader(samples);
    std::string f(h.begin(), h.end());
    for (uint32_t i = 0; i < samples; i++) { const int16_t v = fake::Audio::signal(i); f += char(v & 255), f += char(v >> 8); }
    library.files[number] = f;
  }
  fake::Board board;
  fake::Library library;
  services::Speaker speaker;
};
std::vector<int16_t> pcm(std::initializer_list<Cue> cues, int volume = 80, model::Theme theme = model::Theme::Pluck) {
  std::vector<int16_t> all;
  for (Cue c : cues) {
    sound::CueStream s(c, theme, volume);
    const size_t at = all.size();
    all.resize(at + s.samples());
    s.render(&all[at], s.samples());
  }
  return all;
}
}  // namespace

// Real waits in this file prove that nothing happens. The speaker has a task of its own and nothing marks the absence of a
// sound, so there is no event to wait for. Too short a wait can only miss a mistake, never report one that is not there.

TEST(REQ_SND_5_sound_is_whole_after_a_quiet_spell) {
  Rig r;
  for (int round = 0; round < 2; round++) {
    r.board.sound.forget();
    r.speaker.cue(Cue::Select);
    CHECK(fake::eventually([&] { return r.board.sound.closed == round + 1; }));
    CHECK(r.board.sound.all() == pcm({Cue::Select}));
  }
}
TEST(newer_press_sound_replaces_one_still_waiting) {
  Rig r;
  r.speaker.cue(Cue::Select);
  CHECK(fake::eventually([&] { return !r.board.sound.all().empty(); }));
  r.speaker.cue(Cue::Switch);
  r.speaker.cue(Cue::Back);
  r.speaker.cue(Cue::ComputerAttached);            // an event replaces nothing
  CHECK(r.silentAgain());
  CHECK(r.board.sound.all() == pcm({Cue::Select, Cue::Back, Cue::ComputerAttached}));
  CHECK_EQ(int(r.board.sound.opened), 1);          // the output stayed awake in between
}
TEST(REQ_SND_4_speaker_follows_volume_theme_and_switches) {
  Rig r;
  r.speaker.choose({40, true, false, model::Theme::Soft});
  r.speaker.cue(Cue::Switch);
  CHECK(r.silentAgain());
  CHECK(r.board.sound.all() == pcm({Cue::Switch}, 40, model::Theme::Soft));
  r.board.sound.forget();
  r.speaker.choose({40, false, false, model::Theme::Soft});
  r.speaker.cue(Cue::Switch), r.speaker.cue(Cue::TextReady);
  r.speaker.beginCapture();
  r.speaker.endCapture();
  std::this_thread::sleep_for(std::chrono::milliseconds(50));
  CHECK(r.board.sound.all().empty() && r.board.sound.opened == 1);
}
TEST(REQ_SND_1_chime_is_over_before_capture_and_nothing_sounds_during_it) {
  Rig r;
  r.speaker.cue(Cue::Select);
  CHECK(fake::eventually([&] { return !r.board.sound.all().empty(); }));
  r.speaker.cue(Cue::Switch);                      // still waiting: must not delay the recording
  r.speaker.beginCapture();
  const auto until = pcm({Cue::Select, Cue::RecordingStarts});
  CHECK(r.board.sound.all() == until);
  CHECK(r.board.sound.opened == 1 && r.board.sound.closed == 1);
  for (int c = 0; c < sound::kCues; c++) r.speaker.cue(Cue(c));
  r.note(1, 16000), r.speaker.play(1);
  std::this_thread::sleep_for(std::chrono::milliseconds(50));
  CHECK(r.board.sound.all() == until && r.board.sound.opened == 1);
  CHECK(r.speaker.playback() == Playback::None);
  r.speaker.endCapture();
  r.speaker.beginCapture();                        // at once again: neither chime is lost
  CHECK(r.board.sound.all() == pcm({Cue::Select, Cue::RecordingStarts, Cue::RecordingEnds, Cue::RecordingStarts}) ||
        r.board.sound.all() == pcm({Cue::Select, Cue::RecordingStarts, Cue::RecordingStarts}));
  r.speaker.endCapture();
}
TEST(REQ_PLY_1_note_plays_whole_scaled_only_by_volume) {
  for (int volume : {20, 60, 100}) {
    Rig r(20);
    r.speaker.choose({volume, true, true, model::Theme::Pluck});
    r.note(7, 40001);
    r.speaker.cue(Cue::Select);                    // the press comes first, then the note
    r.speaker.play(7);
    CHECK(r.speaker.playback() == Playback::Playing);
    CHECK(r.finished());
    CHECK(r.speaker.playback() == Playback::Ended && r.library.readers == 0);
    std::vector<int16_t> expected = pcm({Cue::Select}, volume);
    for (uint32_t i = 0; i < 40001; i++)
      expected.push_back(int16_t(std::lround(double(float(fake::Audio::signal(i)) * (float(volume) / 100)))));
    CHECK(r.board.sound.all() == expected);
  }
}
TEST(note_plays_whole_from_a_slow_card) {
  Rig r(20);
  r.library.readPause = 60;                        // 31 ms of sound per read: slower than life
  r.note(1, 30000);
  r.speaker.choose({100, true, true, model::Theme::Pluck});
  r.speaker.play(1);
  CHECK(r.finished());
  const auto all = r.board.sound.all();
  CHECK_EQ(all.size(), size_t(30000));
  bool same = true;
  for (uint32_t i = 0; i < all.size(); i++) same &= all[i] == fake::Audio::signal(i);
  CHECK(same);
}
TEST(playback_stops_at_once_and_can_start_again) {
  Rig r;
  r.note(1, 60 * 16000);
  r.speaker.play(1);
  CHECK(fake::eventually([&] { return r.board.sound.all().size() > 8000; }));
  const int64_t asked = r.board.time.ms();
  const size_t before = r.board.sound.all().size();
  r.speaker.stop();
  r.speaker.cue(Cue::Select);
  CHECK(r.finished());
  CHECK(r.speaker.playback() == Playback::Stopped && r.library.readers == 0);
  CHECK(r.board.time.ms() - asked < 500);
  CHECK(r.silentAgain());
  CHECK(r.board.sound.all().size() - before < 4000 + 2080);
  r.speaker.play(1);
  r.speaker.stop();                                // before the file was even opened
  CHECK(r.finished() && r.speaker.playback() == Playback::Stopped);
  r.speaker.play(1);
  CHECK(fake::eventually([&] { return r.library.readers == 1; }));
  r.speaker.beginCapture();                        // a recording ends playback and lets go of the file
  CHECK(r.finished() && r.speaker.playback() == Playback::Stopped);
  CHECK(fake::eventually([&] { return r.library.readers == 0; }));
  r.speaker.endCapture();
}
TEST(AC_STO_4_unreadable_audio_cannot_be_played) {
  Rig r(20);
  r.note(1, 5000);
  const std::string good = r.library.files[1];
  r.library.files[2] = "";
  r.library.files[3] = good.substr(0, 6000);
  r.library.files[4] = "RIFX" + good.substr(4);
  for (uint32_t number : {2u, 3u, 4u, 99u}) {
    r.speaker.play(number);
    CHECK(r.finished() && r.speaker.playback() == Playback::Failed);
    CHECK(r.library.readers == 0);
  }
  r.library.failReadFrom = 4044;                   // the card fails in the middle
  r.speaker.play(1);
  CHECK(r.finished() && r.speaker.playback() == Playback::Failed);
  r.library.failReadFrom = ~size_t(0);
  r.speaker.play(1);
  CHECK(r.finished() && r.speaker.playback() == Playback::Ended);
}
TEST(event_sounds_are_mixed_into_a_playing_note) {
  Rig r(10);
  r.note(1, 16000);
  std::fill(r.library.files[1].begin() + 44, r.library.files[1].end(), 0);
  r.speaker.play(1);
  r.speaker.cue(Cue::SyncDone);
  CHECK(r.finished());
  CHECK(r.silentAgain());
  const auto all = r.board.sound.all(), sync = pcm({Cue::SyncDone});
  size_t at = 0;
  while (at < all.size() && !all[at]) at++;
  CHECK(at >= 1 && at + sync.size() - 1 <= all.size() && std::equal(sync.begin() + 1, sync.end(), all.begin() + int(at)));
}
TEST(radio_gets_the_output_after_waiting_sounds_and_mixes_the_rest_itself) {
  Rig r;
  r.speaker.cue(Cue::Select);
  r.speaker.lend();
  CHECK(r.board.sound.all() == pcm({Cue::Select}) && r.board.sound.opened == r.board.sound.closed);
  r.speaker.cue(Cue::Volume40), r.speaker.cue(Cue::Volume60);
  CHECK(r.speaker.radioCue() == Cue::Volume60 && !r.speaker.radioCue());
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  CHECK_EQ(int(r.board.sound.opened), 1);
  r.speaker.takeBack();
  r.speaker.cue(Cue::Back);
  CHECK(fake::eventually([&] { return r.board.sound.closed == 2; }));
  CHECK(r.board.sound.all() == pcm({Cue::Select, Cue::Back}));
}
// Select in Radio leaves it, and a double press there records at once: the radio still has the output for a moment, and
// gives it back while the microphone is open. Nothing may be heard then (REQ-SND-1).
TEST(REQ_SND_1_recording_right_after_the_radio_stays_silent) {
  Rig r;
  r.speaker.lend();
  CHECK(r.board.sound.openOutput(24000));
  std::thread radio([&] {
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    r.board.sound.closeOutput();
    r.speaker.takeBack();
  });
  r.speaker.beginCapture();
  CHECK(r.board.sound.openInput());
  r.board.sound.forget();
  r.speaker.cue(Cue::Select);
  r.speaker.takeBack();                             // late, and once too often
  std::this_thread::sleep_for(std::chrono::milliseconds(200));
  CHECK(r.board.sound.all().empty());
  r.board.sound.closeInput();
  radio.join();
  r.speaker.endCapture();
}
TEST(broken_speaker_blocks_nothing) {
  Rig r(20);
  r.board.sound.failOutput = true;
  r.note(1, 5000);
  r.speaker.cue(Cue::Select);
  r.speaker.play(1);
  CHECK(r.finished() && r.speaker.playback() == Playback::Failed);
  r.speaker.beginCapture();
  r.speaker.endCapture();
  CHECK(r.board.sound.all().empty());
}
