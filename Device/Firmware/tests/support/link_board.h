// A board for tests of the links to the app: real sockets on loopback, simulated Wi-Fi and Bluetooth, and a clock
// that is either real or moved by the test. It has no screen, sound or card.
#pragma once
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>
#include <thread>

#include "boards/sim/bluetooth.h"
#include "boards/sim/net.h"
#include "boards/sim/wifi.h"

namespace support {

class TestClock : public platform::Clock {
 public:
  explicit TestClock(bool real) : real_(real) {}
  int64_t ms() override { return real_ ? steady() - start_ : now_.load(); }
  bool utc(int64_t& s) override { s = base_ + ms() / 1000; return set_; }
  void setUtc(int64_t s) override { base_ = s - ms() / 1000, set_ = true; }
  void pass(int64_t ms) { now_ += ms; }
 private:
  static int64_t steady() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
  const bool real_;
  const int64_t start_ = steady();
  std::atomic<int64_t> now_{0}, base_{0};
  std::atomic<bool> set_{false};
};

class TestTasks : public platform::Tasks {
 public:
  TestTasks(TestClock& clock, bool real) : clock_(clock), real_(real) {}
  void start(const char*, platform::Priority, size_t, std::function<void()> body) override { std::thread(std::move(body)).detach(); }
  std::unique_ptr<platform::Signal> signal() override { return std::make_unique<S>(); }
  std::unique_ptr<platform::Mutex> mutex() override { return std::make_unique<M>(); }
  void sleep(int64_t ms) override { real_ ? std::this_thread::sleep_for(std::chrono::milliseconds(ms)) : clock_.pass(ms); if (onSleep) onSleep(); }
  std::function<void()> onSleep;            // lets a test act in the middle of a join
 private:
  struct M : platform::Mutex { std::mutex m; void lock() override { m.lock(); } void unlock() override { m.unlock(); } };
  struct S : platform::Signal {
    std::mutex m; std::condition_variable c; bool on = false;
    void set() override { { std::lock_guard l(m); on = true; } c.notify_one(); }
    bool wait(int64_t ms) override { std::unique_lock l(m); const bool ok = c.wait_for(l, std::chrono::milliseconds(ms), [&] { return on; }); on = false; return ok; }
  };
  TestClock& clock_;
  const bool real_;
};

class TestStore : public platform::Store {
 public:
  bool get(const char* k, std::string& v) override { std::lock_guard l(m_); const auto at = map_.find(k); return at != map_.end() && (v = at->second, true); }
  bool set(const char* k, std::string_view v) override { if (onWrite) onWrite(); std::lock_guard l(m_); if (broken) return false; writes++, map_[k] = v; return true; }
  bool remove(const char* k) override { std::lock_guard l(m_); if (broken) return false; map_.erase(k); return true; }
  bool eraseAll() override { std::lock_guard l(m_); map_.clear(); return true; }
  bool contains(const std::string& bytes) { std::lock_guard l(m_); for (auto& [k, v] : map_) if (v.find(bytes) != std::string::npos) return true; return false; }
  std::function<void()> onWrite;            // a flash chip takes its time: lets a test act meanwhile
  std::atomic<bool> broken{false};
  std::atomic<int> writes{0};
 private:
  std::mutex m_;
  std::map<std::string, std::string> map_;
};

class LinkBoard : public platform::Board {
 public:
  explicit LinkBoard(bool real = false, int bluetoothPort = 0)
      : clock_(real), tasks_(clock_, real), wifi_(clock_, tasks_), bluetooth_(clock_, bluetoothPort) {}
  TestClock& clock() override { return clock_; }
  TestTasks& tasks() override { return tasks_; }
  TestStore& store() override { return store_; }
  sim::Wifi& wifi() override { return wifi_; }
  sim::Net& net() override { return net_; }
  sim::Bluetooth& bluetooth() override { return bluetooth_; }
  platform::Panel& panel() override { return none<platform::Panel>(); }
  platform::Buttons& buttons() override { return none<platform::Buttons>(); }
  platform::Light& light() override { return none<platform::Light>(); }
  platform::Audio& audio() override { return none<platform::Audio>(); }
  platform::Card& card() override { return none<platform::Card>(); }
  platform::Power& power() override { return none<platform::Power>(); }
  platform::MemoryState memory() override { return {}; }
  uint32_t random() override { return 4; }
  void* allocate(size_t n) override { return std::malloc(n); }
  void log(std::string_view) override {}
 private:
  template <class T> [[noreturn]] T& none() { std::fprintf(stderr, "this board has no such part\n"); std::abort(); }
  TestClock clock_;
  TestTasks tasks_;
  TestStore store_;
  sim::Wifi wifi_;
  sim::Net net_;
  sim::Bluetooth bluetooth_;
};

}  // namespace support
