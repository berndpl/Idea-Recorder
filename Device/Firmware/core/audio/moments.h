// The Moments of one recording, in memory planned beforehand (REQ-MOM-1).
#pragma once
#include <cstdint>

namespace audio {

constexpr uint32_t kMomentGapMs = 250;
constexpr uint32_t kLimitSeconds = 60 * 60;                                       // REQ-CAP-1, REQ-CAP-2
constexpr uint32_t kMostMoments = kLimitSeconds * 1000 / kMomentGapMs + 1;

class Moments {
 public:
  explicit Moments(uint32_t* room) : at_(room) {}                                 // for kMostMoments
  void reset() { count_ = 0; }
  // Returns the number of the new Moment, or 0 if it came too soon after the previous one.
  uint32_t add(uint32_t ms) {
    if (count_ == kMostMoments || (count_ && (ms < at_[count_ - 1] || ms - at_[count_ - 1] < kMomentGapMs))) return 0;
    at_[count_] = ms;
    return ++count_;
  }
  uint32_t count() const { return count_; }
  const uint32_t* begin() const { return at_; }
  const uint32_t* end() const { return at_ + count_; }

 private:
  uint32_t* at_;
  uint32_t count_ = 0;
};

}  // namespace audio
