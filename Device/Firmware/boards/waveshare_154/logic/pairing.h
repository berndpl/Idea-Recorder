// Who may pair and when the device takes a new Bluetooth address (spec 5.7, REQ-LOC-7).
#pragma once
#include <cstdint>

namespace w154 {

class PairingRules {
 public:
  void allow(bool on) { allowed_ = on; }
  bool allowed() const { return allowed_; }
  void succeeded() { failures_ = 0; }
  // A refusal because pairing is closed is not a failure.
  void failed() { if (allowed_ && failures_ < kFailures) failures_++; }
  // After three failures in a row, at most every 10 minutes: a phone that holds an outdated pairing then sees a
  // new device and can start again. Asked when no link is open, because the address cannot change during one.
  bool newAddressDue(int64_t nowMs) const {
    return failures_ >= kFailures && (changed_ < 0 || nowMs - changed_ >= kPauseMs);
  }
  void addressChanged(int64_t nowMs) { failures_ = 0; changed_ = nowMs; }

  static constexpr int kFailures = 3;
  static constexpr int64_t kPauseMs = 10 * 60 * 1000;

 private:
  bool allowed_ = false;
  int failures_ = 0;
  int64_t changed_ = -1;
};

}  // namespace w154
