// Turns button edges into gestures. Knows nothing about screens; times are part of the product's feel.
#pragma once
#include <cstdint>

namespace input {

enum class Button : uint8_t { Select, Switch };
enum class Kind : uint8_t {
  Press,        // released before kHoldMs, and no second tap can follow
  Double,       // two presses close together
  Hold,         // still down at kHoldMs; sent at that moment
  HoldEnd,      // that hold was released
  BothShort,    // both buttons, released before kBothMs
  BothLong,     // both buttons, sent when kBothMs is reached
};
struct Gesture {
  Kind kind;
  Button button;
  int64_t at;     // when it was recognized, in ms
  int64_t edge;   // when the finger landed, in ms
};

constexpr int kHoldMs = 320, kDoubleSelectMs = 360, kDoubleSwitchMs = 250, kBounceMs = 40, kBothMs = 3000;

// How a single press is told apart from the first half of a double-tap.
enum class Taps : uint8_t {
  Wait,       // hold a press back until no second tap can come (a note must not flash up)
  Immediate,  // act at once; a second tap in time then arrives as Double
  Single,     // no double-tap in this state: every press stands alone
};

class Recognizer {
 public:
  void setTaps(Button b, Taps t) { taps_[int(b)] = t; }
  void edge(Button b, bool down, int64_t ms);
  // Call when the time given by due() has come, and after every edge.
  void tick(int64_t ms);
  int64_t due() const;
  bool poll(Gesture& out);
  // The gesture just handled ended something (playback, radio, a recording). The second half of a double-tap that
  // follows belongs to it and does nothing.
  void absorb(Button b) { state_[int(b)].absorb = true; }
  bool down(Button b) const { return state_[int(b)].down; }
  bool idle() const { return !state_[0].down && !state_[1].down && count_ == 0 && !pending(0) && !pending(1); }
  // Forgets everything in progress. A button that is still down must be released before it counts again.
  void reset();

 private:
  struct State {
    bool raw = false, down = false, mute = false, held = false, tapped = false, second = false, absorb = false;
    bool sent = false;                                 // the first tap has already acted: another screen may have another rule by now
    int64_t pressed = 0, released = -1000000, tapEdge = 0;
  };
  bool pending(int i) const { return state_[i].tapped && !state_[i].sent; }
  int window(int i) const { return i == 0 ? kDoubleSelectMs : kDoubleSwitchMs; }
  void accept(int i, bool down, int64_t ms);
  void emit(Kind k, int button, int64_t at, int64_t edge);
  State state_[2];
  Taps taps_[2] = {Taps::Wait, Taps::Immediate};
  bool both_ = false, bothSent_ = false;
  int64_t bothSince_ = 0;
  static constexpr int kQueue = 16;
  Gesture queue_[kQueue];
  int head_ = 0, count_ = 0;
};

}  // namespace input
