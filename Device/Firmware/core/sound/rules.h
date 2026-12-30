// When the sounds play (spec 3.8, "When they play"). Decisions only; services/speaker.h makes them heard.
#pragma once
#include <cstdint>
#include <optional>

#include "core/sound/cues.h"

namespace sound {

struct Choices {                       // the part of the settings that sounds depend on
  int volume = 80;
  bool keys = true, recordingSounds = true;
  model::Theme theme = model::Theme::Pluck;
  static Choices from(const model::Settings& s) { return {s.volume, s.keys, s.recordingSounds, s.theme}; }
};

// False if the settings mute the sound, or while a recording is being captured (REQ-SND-3).
bool plays(Cue cue, const Choices& choices, bool capturing);

// Sounds that answer a press. Only the newest of them matters; the others report events and wait their turn.
constexpr bool answersPress(Cue c) {
  return isKey(c) || c == Cue::Deleted || c == Cue::Screenshot || c == Cue::ConnectOpens || c == Cue::ConnectCloses;
}

// What a press did, as far as its sound is concerned.
enum class Step : uint8_t { Forward, Next, Back, Delete, Undo, SettingsHeld, HomeHeld };
// Back covers the back arrow, a cancel and leaving after the last page.
Cue cueFor(Step step);

// Sounds for a computer once the connection has been steady for 0.3 s. A wall charger is not a computer.
class ComputerWatch {
 public:
  std::optional<Cue> update(bool computer, int64_t nowMs);  // silent about the state found at the first call
  bool pending() const { return seen_ != told_; }           // a change waits for its 0.3 s
 private:
  bool started_ = false, seen_ = false, told_ = false;
  int64_t since_ = 0;
};

// Sounds once, about 4 s after the last activity of a sync that sent or deleted something.
class SyncWatch {
 public:
  void activity(bool moved, int64_t nowMs) { moved_ = moved_ || moved, last_ = nowMs; }
  std::optional<Cue> update(int64_t nowMs);
 private:
  bool moved_ = false;
  int64_t last_ = 0;
};

}  // namespace sound
