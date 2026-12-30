// Turns decoded sound of any common rate into 24 kHz mono, in single precision.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace radio {

constexpr int kOutputRate = 24000;

// A windowed-sinc low-pass read at 64 positions between two samples. Its edge lies below 12 kHz (or below
// half the input rate), because everything above would come back as a wrong, lower tone.
class Resampler {
 public:
  bool begin(int rate, int channels);             // 8-48 kHz, 1 or 2 channels; also after a change in the stream
  // `frames` samples per channel, interleaved. Appends to `out`.
  void feed(const int16_t* in, size_t frames, std::vector<int16_t>& out);
  int rate() const { return rate_; }
  int channels() const { return channels_; }
 private:
  static constexpr int kTaps = 32, kPhases = 64;
  int rate_ = 0, channels_ = 0;
  std::array<std::array<float, kTaps>, kPhases> table_{};
  std::array<float, kTaps * 2> past_{};           // written twice, so any window is in one piece
  int head_ = 0;
  uint32_t at_ = 0;                               // time to the next output, in 1/24000 of an input sample
};

// Loudness as a factor that moves to its new value within about 20 ms, so a dip under a cue does not click.
class Gain {
 public:
  void set(float target) { target_ = target; }
  void apply(int16_t* samples, size_t count);
 private:
  float now_ = 1, target_ = 1;
};

}  // namespace radio
