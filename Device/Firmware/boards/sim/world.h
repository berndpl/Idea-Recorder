// Simulated time and tasks.
// Fast mode: one task runs at a time and time jumps to the next event, so a run is repeatable and a week takes
// minutes. Real mode: real threads and real time, for the race checker and for the interactive window.
#pragma once
#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "platform/platform.h"

namespace sim {

// True while a task of the firmware runs code of the simulator that keeps something for a test, such as a log.
// A count of the firmware's memory leaves that out (tests/soak).
inline thread_local bool aside = false;
inline thread_local bool listening = false;         // this task has the microphone open
struct Aside { const bool before = aside; Aside() { aside = true; } ~Aside() { aside = before; } };

// Thrown inside tasks when the simulated power goes away. Nothing else may survive that moment.
struct PowerLost {};

class World {
 public:
  explicit World(bool real = false);
  ~World();
  bool real() const { return real_; }

  // ---- For the test or window that drives the device ----
  int64_t us();                                    // since the world began
  void run(int64_t us);                            // lets the device live for this long
  void skip(int64_t us);                           // time passes while nothing runs: the device is off or asleep
  bool alive() const { return alive_; }            // false after power-off, sleep or restart
  void boot(std::function<void()> main);           // starts the first task
  void kill();                                     // power off: every task ends where it stands

  // ---- For the board ----
  void start(const char* name, platform::Priority p, std::function<void()> body);
  void sleep(int64_t us);
  [[noreturn]] void off();                         // from a task: the device stops here
  void check();                                    // throws PowerLost if the power is gone
  std::unique_ptr<platform::Signal> signal();
  std::unique_ptr<platform::Mutex> mutex();
  // Waits for something outside simulated time, such as a socket. `ready` is asked again and again.
  // expected: an answer is due, so time does not jump ahead until it had a moment to arrive. An idle server
  // does not expect anything; it would only slow down a simulated week.
  bool external(int64_t limitUs, const std::function<bool()>& ready, bool expected);
  std::string where();                             // which task is running or stuck, for a failed test

  struct Task;

 private:
  friend struct FastSignal;
  friend struct FastMutex;
  void block(int64_t until);                       // fast mode: give the baton back
  void wake(Task* t);
  Task* pick();
  const bool real_;
  std::atomic<bool> alive_{false}, dying_{false};
  std::mutex m_;
  std::condition_variable driver_, all_;
  std::vector<std::unique_ptr<Task>> tasks_;
  Task* baton_ = nullptr;
  int64_t now_ = 0;
  bool quiet_ = false;                             // nothing real answered the last time it was given a moment
  uint64_t turn_ = 0;
  int64_t began_ = 0;
};

}  // namespace sim
