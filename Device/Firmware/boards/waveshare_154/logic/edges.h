// Button edges from the interrupt to the application. One writer (the interrupt), one reader, no lock.
#pragma once
#include <atomic>
#include <cstdint>

#include "platform/platform.h"

namespace w154 {

class EdgeQueue {
 public:
  // Called by the interrupt with the level it finds. `always_inline`: the interrupt must not need code from flash.
  [[gnu::always_inline]] inline void seen(bool lower, bool down, int64_t ms) {
    // Same level as before: the button moved and came back before the interrupt ran, for example while flash was
    // being written. Both edges are reported, so that no press is lost.
    if (last_[lower] == down) push(lower, !down, ms);
    push(lower, down, ms);
    last_[lower] = down;
  }
  // The level at start-up. A button that is already down gives one edge with time 0 (platform.h).
  void begin(bool lower, bool down) {
    last_[lower] = down;
    if (down) push(lower, true, 0);
  }
  bool poll(platform::ButtonEdge& out) {
    const uint32_t r = read_.load(std::memory_order_relaxed);
    if (r == written_.load(std::memory_order_acquire)) return false;
    out = ring_[r % kSize];
    read_.store(r + 1, std::memory_order_release);
    return true;
  }

 private:
  static constexpr uint32_t kSize = 128;             // over 30 bouncing presses while the application is busy
  [[gnu::always_inline]] inline void push(bool lower, bool down, int64_t ms) {
    const uint32_t w = written_.load(std::memory_order_relaxed);
    if (w - read_.load(std::memory_order_acquire) == kSize) return;
    ring_[w % kSize] = {lower, down, ms};
    written_.store(w + 1, std::memory_order_release);
  }
  platform::ButtonEdge ring_[kSize] = {};
  bool last_[2] = {};
  std::atomic<uint32_t> written_{0}, read_{0};
};

}  // namespace w154
