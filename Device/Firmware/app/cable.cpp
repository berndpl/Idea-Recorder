// What the Ideas app on a Mac may ask over the USB cable, in every image: open Connect, and close it again (REQ-WIRE).
//
//   IDEAS CONNECT  ->  IDEAS OK <name>   Connect is open; the name is the one announced over Bluetooth
//                      IDEAS BUSY        recording, playing or the like: ask again later
//   IDEAS DONE     ->  IDEAS OK          closes Connect if the cable had opened it
//
// Whoever can plug in the cable holds the Recorder, so this replaces holding both buttons. Nothing else is possible this
// way: no note, name of a network or password passes here, and pairing itself stays with Bluetooth.
#include "app/application.h"

namespace app {
namespace {
constexpr int64_t kAnswerMs = 3000;
constexpr int64_t kWiredMs = 300 * 1000;             // nobody pressed a button, so Connect also closes without one
}  // namespace

// Any task: `make` runs on the application's task, which sees a consistent state, while the caller waits. A request
// nobody waits for any more is dropped, so that Connect does not open by surprise later.
std::string Application::answered(std::function<std::string()> make, int64_t limitMs, const char* late) {
  struct Call { std::string reply; std::unique_ptr<platform::Signal> done; };
  auto call = std::make_shared<Call>();
  call->done = board_.tasks().signal();
  const int64_t end = now() + limitMs;
  post([this, call, end, make = std::move(make)] {
    if (now() < end) call->reply = make();
    call->done->set();
  });
  return call->done->wait(limitMs) && !call->reply.empty() ? call->reply : late;
}

std::string Application::cable(std::string_view line) {
  while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.remove_suffix(1);
  if (line == "IDEAS CONNECT") return answered([this] { return wiredOpen(); }, kAnswerMs, "IDEAS BUSY");
  if (line == "IDEAS DONE") return answered([this] { return wiredDone(); }, kAnswerMs, "IDEAS BUSY");
  return {};                                         // anything else on the port stays without an answer
}

std::string Application::wiredOpen() {
  switch (place_) {
    case Place::Playing: case Place::Radio: case Place::NoCard: case Place::Charge: case Place::Unsupported:
    case Place::Reset: case Place::ResetCard: case Place::ResetEnd: case Place::DeleteAll: return "IDEAS BUSY";
    default: break;
  }
  if (recording_ || undo_.number || clearing_ || recognizer_.down(input::Button::Select) || recognizer_.down(input::Button::Switch)) return "IDEAS BUSY";
  savedNote_ = 0, lastPress_ = now();                // as a press: it does not fall asleep right away
  if (!notice_.empty()) clearNotice();
  if (place_ != Place::Connect) openConnect(), wiredUntil_ = now() + kWiredMs;
  else if (wiredUntil_) wiredUntil_ = now() + kWiredMs;   // opened by hand, it keeps its own rules
  connection_.touched();
  return "IDEAS OK " + name_;
}

std::string Application::wiredDone() {
  if (wiredUntil_) leaveConnect();
  return "IDEAS OK";
}

void Application::wiredTimer() {
  if (!wiredUntil_) return;
  const int64_t t = now();
  if (t < wiredUntil_) return at(wiredUntil_);
  if (connection_.settingUp()) return at(t + 1000);  // a join under way ends first
  leaveConnect();
}

}  // namespace app
