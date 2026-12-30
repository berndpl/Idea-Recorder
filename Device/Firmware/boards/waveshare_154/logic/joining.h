// What a failed attempt to join a Wi-Fi network means, from the reason numbers of ESP-IDF.
#pragma once
#include <cstdint>

#include "platform/platform.h"

namespace w154 {

constexpr int64_t kJoinLimitMs = 14000, kScanLimitMs = 5000, kTimeLimitMs = 10000;

class JoinAttempt {
 public:
  // The link broke or could not be made. True: try again at once. False: result() is final.
  bool failed(int reason);
  // Time is over. Joined but without an address counts as no answer.
  platform::Join late() const { return linked_ ? platform::Join::NoAnswer : result_; }
  void linked() { linked_ = true; }
  platform::Join result() const { return result_; }

 private:
  bool linked_ = false;
  int refused_ = 0, missing_ = 0;
  platform::Join result_ = platform::Join::NoAnswer;
};

}  // namespace w154
