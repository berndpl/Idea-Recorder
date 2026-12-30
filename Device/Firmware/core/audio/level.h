// Judges and pictures a recording while it is captured, in fixed memory whatever its length (REQ-REC-5).
#pragma once
#include <cstddef>
#include <cstdint>

#include "core/model/note.h"

namespace audio {

constexpr uint32_t kShortest = 2 * 16000;       // samples: a shorter recording is discarded
constexpr uint32_t kLeastLoud = 80 * 16;        // samples that must be loud in total: 80 ms
constexpr int kLoudPeak = 65;                   // -54 dBFS, as the peak of a tone ...
constexpr int kLoudRms = 46;                    // ... and as its effective value

class LevelMeter {
 public:
  // The constant offset of the microphone can only be told from sound over a longer stretch. Therefore two
  // seconds are kept and judged together. Two seconds, because nothing shorter is ever judged.
  static constexpr size_t kStretch = kShortest;
  explicit LevelMeter(int16_t* stretch) : stretch_(stretch) { reset(); }   // room for kStretch samples
  void reset();
  void add(const int16_t* samples, size_t count);
  uint32_t samples() const { return total_; }
  bool usable();                                // asked once, after the last sample
  uint32_t loud() const { return loud_; }       // loud samples in the stretches judged so far
  void wave(uint8_t (&bars)[model::kWaveBars]) const;   // 0 to 15, against the loudest part

 private:
  void judge();
  // Loudness over time: when all pieces are used, neighbours are joined and each piece covers twice as much.
  struct Piece { int64_t sum; uint64_t squares; uint32_t count; };
  static constexpr uint32_t kPieces = 4 * model::kWaveBars;
  int16_t* stretch_;
  size_t held_;
  uint32_t total_, loud_, used_, pieceSize_, sinceLoud_;
  float offset_;
  Piece pieces_[kPieces];
};

// Applies the volume (sound::gain). At 1 the samples stay exactly as they are.
void scale(const int16_t* in, int16_t* out, size_t count, float gain);

}  // namespace audio
