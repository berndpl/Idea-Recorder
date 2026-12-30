// The only user of the panel. Draws the newest picture and drops older ones that were never shown, so a slow
// panel never holds up the buttons, a recording or the network (REQ-CAP-3, REQ-EPD-5).
#pragma once
#include <atomic>
#include <functional>
#include <memory>

#include "platform/platform.h"

namespace services {

class Screen {
 public:
  // REQ-EPD-2 and 3. kMost is above the 24 that browsing may use, and is only reached without any large change.
  static constexpr int kLarge = 8, kMost = 40;
  enum class Change : uint8_t {
    Small,     // focus, page, a value
    Large,     // hold of Switch: clears ghosting if enough has gathered
    Picture,   // sleep picture: always a full refresh
  };
  struct Report { int64_t start, end; bool full, ok; };

  explicit Screen(platform::Board& board);
  void start(size_t stackBytes = 4096);
  // Called on the screen's task after each refresh.
  void onShown(std::function<void(const Report&)> f) { shown_ = std::move(f); }
  void show(const gfx::Canvas& upright, gfx::Turn turn, Change change);
  bool settled();                         // the newest picture is on the glass, or the panel has failed
  bool waitSettled(int64_t limitMs);
  void copyGlass(gfx::Canvas& out);       // upright, as last shown
  bool failed() const { return failed_; }

 private:
  void run();
  platform::Board& board_;
  std::unique_ptr<platform::Mutex> lock_;
  std::unique_ptr<platform::Signal> work_, idle_;
  gfx::Canvas next_, drawing_, glass_, turned_;
  gfx::Turn turn_ = gfx::Turn::None;
  bool waiting_ = false, busy_ = false, large_ = false, picture_ = false, cold_ = true;
  int partials_ = 0;
  std::atomic<bool> failed_{false};
  std::function<void(const Report&)> shown_;
};

}  // namespace services
