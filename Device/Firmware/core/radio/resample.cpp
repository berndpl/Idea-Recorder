#include "core/radio/resample.h"

#include <algorithm>
#include <cmath>

namespace radio {

bool Resampler::begin(int rate, int channels) {
  if (rate < 8000 || rate > 48000 || channels < 1 || channels > 2) return false;
  if (rate == rate_ && channels == channels_) return true;
  rate_ = rate, channels_ = channels, head_ = 0, at_ = 0;
  past_.fill(0);
  constexpr float pi = 3.14159265f;
  // Edge in cycles per input sample. 0.45 leaves room for the slope of 32 taps.
  const float edge = 0.45f * std::min(1.0f, float(kOutputRate) / float(rate));
  for (int p = 0; p < kPhases; p++) {
    float sum = 0;
    auto& row = table_[size_t(p)];
    for (int t = 0; t < kTaps; t++) {
      const float x = float(t - kTaps / 2 + 1) - float(p) / kPhases;
      const float w = 0.42f + 0.5f * std::cos(2 * pi * x / kTaps) + 0.08f * std::cos(4 * pi * x / kTaps);  // Blackman
      const float v = std::fabs(x) < 1e-6f ? 2 * edge : std::sin(2 * pi * edge * x) / (pi * x);
      row[size_t(t)] = std::fabs(x) >= kTaps / 2 ? 0 : v * w;
      sum += row[size_t(t)];
    }
    for (float& v : row) v /= sum;                // the same loudness at every position
  }
  return true;
}

void Resampler::feed(const int16_t* in, size_t frames, std::vector<int16_t>& out) {
  for (size_t i = 0; i < frames; i++) {
    const float v = channels_ == 2 ? 0.5f * (float(in[i * 2]) + float(in[i * 2 + 1])) : float(in[i]);
    past_[size_t(head_)] = past_[size_t(head_ + kTaps)] = v;
    head_ = (head_ + 1) % kTaps;
    // One input sample lasts 24000 units, one output sample rate_ units.
    while (at_ < uint32_t(kOutputRate)) {
      const auto& row = table_[at_ * kPhases / kOutputRate];
      const float* w = &past_[size_t(head_)];
      float sum = 0;
      for (int t = 0; t < kTaps; t++) sum += w[t] * row[size_t(t)];
      out.push_back(int16_t(std::lround(std::clamp(sum, -32768.0f, 32767.0f))));
      at_ += uint32_t(rate_);
    }
    at_ -= uint32_t(kOutputRate);
  }
}

void Gain::apply(int16_t* s, size_t count) {
  constexpr float step = 1.0f / (0.020f * kOutputRate);
  for (size_t i = 0; i < count; i++) {
    if (now_ < target_) now_ = std::min(target_, now_ + step);
    else if (now_ > target_) now_ = std::max(target_, now_ - step);
    s[i] = int16_t(std::clamp(float(s[i]) * now_, -32768.0f, 32767.0f));
  }
}

}  // namespace radio
