// The only owner of the loudspeaker: sounds, playback of notes, and lending the output to the radio.
#pragma once
#include <functional>
#include <memory>
#include <optional>

#include "core/audio/ring.h"
#include "core/sound/rules.h"
#include "platform/platform.h"
#include "services/library.h"

namespace services {

enum class Playback : uint8_t { None, Playing, Ended, Stopped, Failed };   // Failed: Cannot play

// Every call returns at once unless its comment says otherwise, and may come from any task.
class Speaker {
 public:
  Speaker(platform::Board& board, Library& library);
  // Once at start-up. `changed` is called on another task whenever playback() has changed: only signal in it.
  bool begin(std::function<void()> changed = {});
  void choose(const sound::Choices& choices);      // after start-up and after every change of the settings

  // Asks for a sound; settings and recording may mute it. Call it before slow work.
  void cue(sound::Cue cue);

  void play(uint32_t note);                        // ignored while a note plays or the output is held
  void stop();
  Playback playback();                             // once it is not Playing, the note's file is closed

  // Silence for a recording: ends playback, plays the start chime if it is on, and waits until all of it was
  // heard and the output is off. Until endCapture() nothing can open the output again (REQ-SND-1, REQ-SND-3).
  void beginCapture();
  void endCapture();                               // the end chime starts at once

  // The radio takes the output over. Waits until sounds already asked for were heard, below 1 s.
  void lend();
  void takeBack();
  std::optional<sound::Cue> radioCue();            // a sound for the radio to mix into its stream, newest only

 private:
  enum class Hold : uint8_t { None, Capture, Radio };
  enum class Feed : uint8_t { Idle, Opening, Filling, AllRead, Failed, Ending };
  static constexpr size_t kBlock = 256;            // 16 ms: how fast stop() and a new volume are heard
  static constexpr size_t kPiece = 2048;           // samples per card read
  void runOutput();
  void runFeed();
  bool open();
  void shut();
  void sing(sound::Cue cue);
  bool write(const int16_t* samples, size_t count);
  void playNote();
  void feedNote(uint32_t note);
  bool hold(Hold kind);                            // false: a recording has the sound
  void release(Hold kind);
  void haltNote();                                 // with the lock held

  platform::Board& board_;
  Library& library_;
  std::function<void()> changed_;
  std::unique_ptr<platform::Mutex> mutex_;
  std::unique_ptr<platform::Signal> wake_, feedWake_, held_;

  // Guarded by mutex_.
  sound::Choices choices_;
  std::optional<sound::Cue> chime_, press_, radioCue_;
  sound::Cue events_[4] = {};
  int eventCount_ = 0;
  Hold hold_ = Hold::None;
  bool quiet_ = false;                             // the hold is in effect
  std::optional<uint32_t> wanted_;
  Feed feed_ = Feed::Idle;
  bool stop_ = false;
  Playback playback_ = Playback::None, result_ = Playback::None;

  // Owned by the output task.
  bool isOpen_ = false;
  int16_t block_[kBlock];
  // Between the feeding and the output task.
  audio::Ring ring_;
  int16_t piece_[kPiece];                          // owned by the feeding task
};

}  // namespace services
