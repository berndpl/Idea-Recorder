// Samples on their way from one task to one other. Neither side ever waits for the other or takes a lock.
#pragma once
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace audio {

class Ring {
 public:
  struct Span { const int16_t* data; size_t count; };
  void use(int16_t* room, uint32_t capacity) { room_ = room, capacity_ = capacity; }
  void reset() { written_.store(0), read_.store(0); }          // only while neither side is at work
  uint32_t capacity() const { return capacity_; }
  uint32_t filled() const { return written_.load(std::memory_order_acquire) - read_.load(std::memory_order_acquire); }
  // Writer. Takes what fits and returns how much that was.
  size_t write(const int16_t* in, size_t count) {
    const uint32_t w = written_.load(std::memory_order_relaxed);
    const size_t n = std::min<size_t>(count, capacity_ - (w - read_.load(std::memory_order_acquire)));
    const size_t at = w % capacity_, first = std::min<size_t>(n, capacity_ - at);
    std::memcpy(room_ + at, in, first * sizeof *in);
    std::memcpy(room_, in + first, (n - first) * sizeof *in);
    written_.store(w + uint32_t(n), std::memory_order_release);
    return n;
  }
  // Reader. The samples stay in place until consume().
  Span peek(size_t most) const {
    const uint32_t r = read_.load(std::memory_order_relaxed), at = r % capacity_;
    const size_t n = written_.load(std::memory_order_acquire) - r;
    return {room_ + at, std::min({n, most, size_t(capacity_ - at)})};
  }
  void consume(size_t count) { read_.store(read_.load(std::memory_order_relaxed) + uint32_t(count), std::memory_order_release); }

 private:
  // Totals since reset(), so that full and empty differ. 32 bits last for 74 hours of sound.
  std::atomic<uint32_t> written_{0}, read_{0};
  int16_t* room_ = nullptr;
  uint32_t capacity_ = 0;
};

}  // namespace audio
