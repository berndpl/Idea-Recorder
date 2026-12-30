// Sleep: when, with which picture, and what a timer wake does (spec 4.9).
#include <algorithm>

#include "app/application.h"
#include "platform/build.h"

namespace app {

using services::Screen;

namespace {
constexpr int64_t kHour = 3600, kConnectMs = 300 * 1000, kComputerMs = 600 * 1000;
constexpr int64_t kPauseMs = 600 * 1000, kOnlineMs = 180 * 1000, kRecent = 10 * 1000;
}  // namespace

bool Application::pressed() {
  platform::ButtonEdge e;
  bool any = false;
  while (board_.buttons().poll(e)) {
    const bool isSwitch = this->isSwitch(e);
    // The press that chose Sleep now may still bounce: that is no new press (spec 3.2).
    const bool bounce = e.down && e.ms - upAt_[isSwitch] < input::kBounceMs;
    raw_[isSwitch] = e.down;
    if (!e.down) upAt_[isSwitch] = e.ms;
    recognizer_.edge(input::Button(isSwitch), e.down, e.ms);
    any = any || (e.down && !bounce);
  }
  if (any) recognizer_.reset(), lastPress_ = now();  // this press only wakes (REQ-PWR-5)
  return any;
}

void Application::restIfIdle() {
  if (recording_ || undo_.number || working_ || place_ == Place::Playing || place_ == Place::Radio || place_ == Place::ResetEnd) return;
  const int64_t t = now();
  if (place_ == Place::Charge) {
    if (screen_.settled() || screen_.failed()) rest(false);
    else at(t + 100);
    return;
  }
  int64_t from = lastPress_, limit = int64_t(s_.sleepSeconds()) * 1000;
  if (place_ == Place::Connect) {
    if (connection_.settingUp()) return at(t + 1000);
    from = std::max(from, connection_.lastSetupMs()), limit = kConnectMs;
  }
  if (battery_.computer()) limit = std::max(limit, kComputerMs);
  const int64_t due = std::max(from + limit, options_.awakeAtLeast);
  if (t < due) return at(due);
  const int64_t last = std::max(server_.lastRequestMs(), link_.lastRequestMs());
  if (server_.moving() || link_.moving() || online_.running() || compact_.working()) return at(t + 1000);
  if (last > 0 && t - last < kRecent && t < due + kPauseMs) return at(last + kRecent);
  if (online_.wantsAwake() && allowed() && t < due + kOnlineMs) return at(t + 1000);
  rest(false);
}

void Application::saveBattery() {
  if (cardReady_) library_->saveBlob("battery", battery_.pack());
}

// The picture of the latest topic. Hero shows the one Home shows; the list, the newest note that has one. Without any, the
// same abstract drawing as Home without recordings: it says nothing, and covers whatever was open.
ui::Body Application::sleepPicture() {
  if (!cardReady_) return ui::HeroSleep{};
  if (s_.home == model::Home::Hero) {
    if (loadHome(0) && !rows_.empty()) return ui::HeroSleep{homeVisual_, awaitingHeroTopic(rows_.front())};
    return ui::HeroSleep{};
  }
  std::vector<model::Note> notes;
  if (!library_->list(0, 20, notes)) return ui::HeroSleep{};
  for (const auto& n : notes) {
    Book b;
    if (n.insights && openBook(*library_, n.number, b) && b.picture()) return ui::TopicPicture{*b.insights, n.number};
  }
  return ui::HeroSleep{};
}

// Draws the picture and turns the device off. Returns false if a press came in time.
bool Application::rest(bool byUser) {
  const bool charge = battery_.mustRest();
  const auto show = [&] {
    ui::Context c = context();
    canvas_.clear();
    if (charge) {
      ui::Charge p;
      p.percent = battery_.percent(), p.points = points(power::Range::SinceCharge, p.begin, p.end);
      ui::draw(canvas_, c, {}, p);
    } else {
      ui::draw(canvas_, c, {}, sleepPicture());
    }
    screen_.show(canvas_, ui::turn(s_), Screen::Change::Picture);
    const int64_t end = now() + 6000;
    while (!screen_.waitSettled(50) && now() < end)
      if (pressed()) pressed_ = true;
    if (pressed()) pressed_ = true;
    return !pressed_;
  };
  const auto back = [&] {                            // awake again, on Home (REQ-PWR-5)
    resting_ = false, pressed_ = false;
    if (place_ == Place::Connect) letPlaceGo();
    screen_.waitSettled(3000);
    if (cardReady_) enterHome();
    else place_ = Place::NoCard, dirty_ = true;
    lastPress_ = now();
    online_.changed();
    return false;
  };
  pressed_ = false, asked_ = false;
  if (byUser) screen_.waitSettled(3000);
  resting_ = true;                                   // nothing new starts
  notice_.clear(), noticeUntil_ = 0;
  if (place_ != Place::Charge || !screen_.settled()) {
    if (!show()) return back();
  }
  while (now() < options_.awakeAtLeast) {            // development: time for commands over USB after every start, also here
    if (pressed() || asked_) return back();
    board_.tasks().sleep(50);
  }
  saveBattery();
  server_.serve(false);
  connection_.sleep();
  speaker_.stop();
  for (int i = 0; i < 100 && online_.running(); i++) {     // it lets go within 5 s
    board_.tasks().sleep(50);
    if (pressed()) pressed_ = true;
  }
  // A deletion that waited for a reader ends now: the links are closed, and a hidden note would come back at the next start.
  for (int i = 0; i < 100 && undo_.number; i++) {
    deleteNow();
    if (undo_.number) board_.tasks().sleep(50);
    if (pressed()) pressed_ = true;
  }
  if (pressed_) {                                    // too late to go on as if nothing had happened: start afresh
    library_->close();
    board_.power().restart();
  }
  sleepNow();
}

void Application::sleepNow() {
  int64_t next = kHour;                              // the hourly battery reading
  if (options_.longestSleep) next = std::min<int64_t>(next, options_.longestSleep);
  board_.log("[Sleep] " + std::to_string(next) + " s");
  library_->close();
  board_.light().set(false);
  board_.panel().sleep();
  for (;;) board_.power().sleep(next);                // never returns; GCC does not believe that of a virtual function
}

// The timer woke the device: read the battery and sleep again, without ever showing Home. The picture stays as it is, unless
// it still says Charge now. Returns only if somebody pressed a button meanwhile.
void Application::timerWake() {
  resting_ = false;
  if (pressed()) return;
  saveBattery();
  if (battery_.mustRest()) {
    if (!wasLow_) rest(false);                       // draws Charge now, once
    if (!pressed()) sleepNow();
    return;
  }
  if (!wasLow_) {
    while (now() < options_.awakeAtLeast) {          // development: time for commands over USB
      if (pressed() || asked_) return;               // the loop answers, and then stays awake as after a press
      board_.tasks().sleep(50);
    }
    sleepNow();
  }
  pressed_ = false;
  ui::Context c = context();
  canvas_.clear();
  ui::draw(canvas_, c, {}, sleepPicture());
  screen_.show(canvas_, ui::turn(s_), Screen::Change::Picture);
  while (!screen_.waitSettled(50) && !screen_.failed()) if (pressed()) pressed_ = true;
  if (pressed_ || pressed()) return;
  sleepNow();
}

}  // namespace app
