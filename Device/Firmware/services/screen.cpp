#include "services/screen.h"

namespace services {

using platform::Lock;

Screen::Screen(platform::Board& board)
    : board_(board), lock_(board.tasks().mutex()), work_(board.tasks().signal()), idle_(board.tasks().signal()) {}

void Screen::start(size_t stackBytes) {
  board_.tasks().start("screen", platform::Priority::Normal, stackBytes, [this] { run(); });
}

void Screen::show(const gfx::Canvas& upright, gfx::Turn turn, Change change) {
  {
    Lock hold(*lock_);
    next_ = upright, turn_ = turn, waiting_ = true;
    large_ = large_ || change == Change::Large;
    picture_ = change == Change::Picture;
  }
  work_->set();
}

void Screen::run() {
  for (;;) {
    bool full, turned;
    {
      Lock hold(*lock_);
      turned = waiting_;
      if (waiting_) {
        waiting_ = false, busy_ = true;
        // After a start the panel had no power and does not know its picture: only a full refresh is right.
        full = cold_ || picture_ || (large_ && partials_ >= kLarge) || partials_ >= kMost;
        if (!full && next_ == glass_) {                // nothing to see: no refresh
          busy_ = false, large_ = false, turned = false;
        } else {
          drawing_ = next_;
          gfx::rotate(next_, turn_, turned_);
          large_ = false;
        }
      }
    }
    if (!turned) {
      idle_->set();
      work_->wait(-1);
      continue;
    }
    Report r{board_.clock().ms(), 0, full, false};
    r.ok = !failed_ && board_.panel().show(turned_, full ? platform::Refresh::Full : platform::Refresh::Partial);
    r.end = board_.clock().ms();
    if (!r.ok) failed_ = true;
    {
      Lock hold(*lock_);
      busy_ = false, cold_ = false;
      glass_ = drawing_;
      partials_ = full ? 0 : partials_ + 1;
    }
    if (shown_) shown_(r);
  }
}

bool Screen::settled() {
  Lock hold(*lock_);
  return !waiting_ && !busy_;
}
bool Screen::waitSettled(int64_t limitMs) {
  const int64_t end = board_.clock().ms() + limitMs;
  while (!settled()) {
    const int64_t left = end - board_.clock().ms();
    if (left <= 0) return false;
    idle_->wait(left < 50 ? left : 50);
  }
  return true;
}
void Screen::copyGlass(gfx::Canvas& out) {
  Lock hold(*lock_);
  out = glass_;
}

}  // namespace services
