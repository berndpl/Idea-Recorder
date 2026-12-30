// Every sound of the device, calculated from the written description in spec 3.8. There are no audio files.
#pragma once
#include <cstddef>
#include <cstdint>
#include <span>

#include "core/model/settings.h"

namespace sound {

enum class Cue : uint8_t {
  RecordingStarts, RecordingEnds,
  Select, Switch, Back, SettingsHeld, HomeHeld,                       // these five differ by theme
  SyncDone, ComputerAttached, ComputerDetached, Deleted, Screenshot, TextReady,   // of these, Deleted differs as well
  Volume20, Volume40, Volume60, Volume80, Volume100,                  // radio only
  ConnectOpens, ConnectCloses,
};
constexpr int kCues = 20;
constexpr bool isKey(Cue c) { return c >= Cue::Select && c <= Cue::HomeHeld; }
constexpr bool isVolumeNote(Cue c) { return c >= Cue::Volume20 && c <= Cue::Volume100; }
Cue volumeNote(int volume);            // 20 to 100

// One struck note or burst of noise. Times in ms.
// Levels are shares of the reference peak and name the envelope at the very start of the strike.
struct Strike {
  float at, length;
  float hz, toHz, glide;               // pitch moves from hz to toHz during glide
  float rise, fade;                    // fade: time to 1/e; 0 is a straight line to silence over the length
  float tone, noise;                   // levels of the sine and of the noise
  uint8_t flips;                       // chance in 256 that the noise changes sign: 128 is white, more is brighter
};
constexpr int kMaxStrikes = 3;
std::span<const Strike> strikes(Cue cue, model::Theme theme);

// The peak that 100 % stands for, about -4.3 dBFS.
constexpr float kReferencePeak = 19973.0f;
// The one place that turns the Volume setting into loudness: a plain share, for sounds and notes alike.
constexpr float gain(int volume) { return float(volume < 0 ? 0 : volume > 100 ? 100 : volume) / 100.0f; }

// Renders one sound block by block, the same samples whatever the block size. Allocates nothing.
class CueStream {
 public:
  CueStream() = default;
  CueStream(Cue cue, model::Theme theme, int volume, int sampleRate = 16000);
  // Returns the number of samples written; fewer than asked only at the end.
  size_t render(int16_t* out, size_t count);
  // Adds the sound to a running stream. Under a radio volume note the stream dips to half and returns.
  void mix(int16_t* stream, size_t count);
  bool done() const { return position_ >= total_; }
  uint32_t samples() const { return total_; }

 private:
  struct Voice {
    uint32_t begin = 0, end = 0, glideEnd = 0, rise = 0, release = 0;
    float phase = 0, step = 0, sink = 0, envelope = 1, decay = 1, slope = 0, tone = 0, noise = 0, sign = 1;
    uint32_t random = 1;
    uint8_t flips = 128;
  };
  float next(float& loudest);
  Voice voices_[kMaxStrikes];
  uint32_t count_ = 0, position_ = 0, total_ = 0;
  float dip_ = 0;
};

}  // namespace sound
