#include "core/input/gestures.h"

namespace input {

void Recognizer::emit(Kind k, int b, int64_t at, int64_t edge) {
  if (count_ == kQueue) return;  // cannot happen while the app reads the queue after every edge
  queue_[(head_ + count_++) % kQueue] = {k, Button(b), at, edge};
}

bool Recognizer::poll(Gesture& out) {
  if (!count_) return false;
  out = queue_[head_];
  head_ = (head_ + 1) % kQueue;
  count_--;
  return true;
}

void Recognizer::reset() {
  for (State& s : state_) {
    const bool raw = s.raw, down = s.down, absorb = s.absorb;
    const int64_t released = s.released;
    s = State{};
    s.raw = raw, s.down = down, s.mute = down, s.released = released, s.absorb = absorb;
  }
  both_ = bothSent_ = false;
  count_ = 0;
}

void Recognizer::edge(Button b, bool down, int64_t ms) {
  tick(ms);  // anything that was due before this edge happened first
  State& s = state_[int(b)];
  s.raw = down;
  // Contact bounce after a release belongs to that press. After a press it is
  // ignored for the same time; tick() accepts the state that remains.
  const int64_t since = ms - (s.down ? s.pressed : s.released);
  if (down != s.down && since >= kBounceMs) accept(int(b), down, ms);
}

void Recognizer::accept(int i, bool down, int64_t ms) {
  State& s = state_[i];
  State& other = state_[1 - i];
  s.down = down;
  if (down) {
    s.pressed = ms;
    s.mute = false;
    s.held = false;
    // Both buttons win over any single gesture that has not been recognized yet.
    if (other.down && !other.held && !other.mute) {
      both_ = true, bothSent_ = false, bothSince_ = ms;
      s.mute = other.mute = true;
      s.tapped = other.tapped = false;
      return;
    }
    if (s.absorb) {
      s.absorb = false;
      if (ms - s.released <= window(i)) {
        s.mute = true, s.tapped = s.second = false;
        return;
      }
    }
    s.second = s.tapped && ms - s.released <= window(i) && taps_[i] != Taps::Single;
    if (s.tapped && !s.second) s.tapped = false;
    return;
  }
  s.released = ms;
  if (both_) {
    if (!bothSent_) emit(Kind::BothShort, i, ms, bothSince_);
    both_ = false, bothSent_ = false;
    return;
  }
  if (s.mute) {
    s.mute = false;
    return;
  }
  if (s.held) {
    s.held = false;
    emit(Kind::HoldEnd, i, ms, s.pressed);
    return;
  }
  if (s.second) {
    s.second = s.tapped = false;
    emit(Kind::Double, i, ms, s.pressed);
    return;
  }
  s.sent = taps_[i] != Taps::Wait;
  if (s.sent) emit(Kind::Press, i, ms, s.pressed);
  s.tapped = taps_[i] != Taps::Single;
  s.tapEdge = s.pressed;
}

void Recognizer::tick(int64_t ms) {
  for (int i = 0; i < 2; i++) {
    State& s = state_[i];
    const int64_t settled = (s.down ? s.pressed : s.released) + kBounceMs;
    if (s.raw != s.down && ms >= settled) accept(i, s.raw, settled);
    if (s.down && !s.mute && !s.held && ms >= s.pressed + kHoldMs) {
      // A tap followed by a hold is no double-tap: the tap acts, then the hold.
      if (s.tapped && !s.sent) emit(Kind::Press, i, s.pressed + kHoldMs, s.tapEdge);
      s.tapped = s.second = false;
      s.held = true;
      emit(Kind::Hold, i, s.pressed + kHoldMs, s.pressed);
    }
    if (s.tapped && !s.down && ms > s.released + window(i)) {
      s.tapped = false;
      if (!s.sent) emit(Kind::Press, i, s.released + window(i), s.tapEdge);
    }
  }
  if (both_ && !bothSent_ && ms >= bothSince_ + kBothMs) {
    bothSent_ = true;
    emit(Kind::BothLong, 0, bothSince_ + kBothMs, bothSince_);
  }
}

int64_t Recognizer::due() const {
  int64_t next = INT64_MAX;
  auto at = [&](int64_t t) { if (t < next) next = t; };
  for (int i = 0; i < 2; i++) {
    const State& s = state_[i];
    if (s.raw != s.down) at((s.down ? s.pressed : s.released) + kBounceMs);
    if (s.down && !s.mute && !s.held) at(s.pressed + kHoldMs);
    if (s.tapped && !s.down) at(s.released + window(i) + 1);
  }
  if (both_ && !bothSent_) at(bothSince_ + kBothMs);
  return next;
}

}  // namespace input
