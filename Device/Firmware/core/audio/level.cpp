#include "core/audio/level.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace audio {

namespace {
constexpr uint32_t kFirstPiece = 160;           // 10 ms
constexpr size_t kBlock = 160;
// A tone passes through zero twice per period. Up to 5 ms between two loud samples belong to the sound.
constexpr uint32_t kBridge = 5 * 16;
}  // namespace

void LevelMeter::reset() {
  held_ = 0, total_ = loud_ = used_ = 0, pieceSize_ = kFirstPiece, sinceLoud_ = kBridge + 1, offset_ = 0;
}

void LevelMeter::add(const int16_t* in, size_t count) {
  for (size_t i = 0; i < count;) {
    if (!used_ || pieces_[used_ - 1].count == pieceSize_) {
      if (used_ == kPieces) {
        for (uint32_t k = 0; k < kPieces / 2; k++) {
          const Piece &a = pieces_[2 * k], &b = pieces_[2 * k + 1];
          pieces_[k] = {a.sum + b.sum, a.squares + b.squares, a.count + b.count};
        }
        used_ = kPieces / 2, pieceSize_ *= 2;
      }
      pieces_[used_++] = {0, 0, 0};
    }
    Piece& p = pieces_[used_ - 1];
    const size_t n = std::min({count - i, size_t(pieceSize_ - p.count), kStretch - held_});
    int64_t sum = 0;
    uint64_t squares = 0;
    for (size_t k = 0; k < n; k++) {
      const int32_t v = in[i + k];
      sum += v, squares += uint32_t(v * v);
    }
    p.sum += sum, p.squares += squares, p.count += uint32_t(n);
    std::memcpy(stretch_ + held_, in + i, n * sizeof *in);
    held_ += n, total_ += uint32_t(n), i += n;
    if (held_ == kStretch) judge();
  }
}

void LevelMeter::judge() {
  if (!held_) return;
  if (loud_ < kLeastLoud) {                     // once there is enough, the rest need not be judged
    // A short rest at the end may be mostly sound, so it is measured against the offset known by then.
    if (held_ == kStretch || total_ == held_) {
      int64_t sum = 0;
      for (size_t i = 0; i < held_; i++) sum += stretch_[i];
      offset_ = float(sum) / float(held_);
    }
    for (size_t from = 0; from < held_; from += kBlock) {
      const size_t to = std::min(held_, from + kBlock);
      float squares = 0;
      uint32_t loud = 0;
      for (size_t i = from; i < to; i++) {
        const float v = float(stretch_[i]) - offset_;
        squares += v * v;
        if (std::fabs(v) < float(kLoudPeak)) { sinceLoud_++; continue; }
        loud += sinceLoud_ < kBridge ? sinceLoud_ + 1 : 1;
        sinceLoud_ = 0;
      }
      // Single high samples in quiet noise are not sound: the block as a whole must be loud too.
      if (squares >= float(kLoudRms * kLoudRms) * float(to - from)) loud_ += loud;
    }
  }
  held_ = 0;
}

bool LevelMeter::usable() {
  judge();
  return total_ >= kShortest && loud_ >= kLeastLoud;
}

void LevelMeter::wave(uint8_t (&bars)[model::kWaveBars]) const {
  float level[model::kWaveBars] = {}, highest = 0;
  for (uint32_t i = 0; i < uint32_t(model::kWaveBars) && used_; i++) {
    const uint32_t from = i * used_ / model::kWaveBars, to = std::max(from + 1, (i + 1) * used_ / model::kWaveBars);
    Piece all{0, 0, 0};
    for (uint32_t k = from; k < to; k++)
      all.sum += pieces_[k].sum, all.squares += pieces_[k].squares, all.count += pieces_[k].count;
    // The spread around the mean, which leaves a constant offset out.
    const float mean = float(all.sum) / float(all.count);
    level[i] = std::sqrt(std::max(0.0f, float(all.squares) / float(all.count) - mean * mean));
    highest = std::max(highest, level[i]);
  }
  // The square root lets quiet speech beside loud speech still be seen in a picture 15 steps high.
  for (int i = 0; i < model::kWaveBars; i++)
    bars[i] = highest < 1 ? uint8_t(0) : uint8_t(std::lround(15 * std::sqrt(level[i] / highest)));
}

void scale(const int16_t* in, int16_t* out, size_t count, float gain) {
  for (size_t i = 0; i < count; i++) out[i] = int16_t(std::lround(std::clamp(float(in[i]) * gain, -32768.0f, 32767.0f)));
}

}  // namespace audio
