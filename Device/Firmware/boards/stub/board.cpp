#include "boards/stub/board.h"

#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <map>
#include <mutex>
#include <random>
#include <thread>
#include <utility>

namespace stub {
namespace {
// Time and tasks come from the C++ library here, from the system of the chip on a real board.
class Clock final : public platform::Clock {
 public:
  int64_t ms() override {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now() - start_).count();
  }
  bool utc(int64_t&) override { return false; }
  void setUtc(int64_t) override {}
 private:
  const std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
};
class Signal final : public platform::Signal {
 public:
  void set() override {
    std::lock_guard l(m_);
    on_ = true;
    c_.notify_one();
  }
  bool wait(int64_t ms) override {
    std::unique_lock l(m_);
    if (ms < 0) c_.wait(l, [this] { return on_; });
    else c_.wait_for(l, std::chrono::milliseconds(ms), [this] { return on_; });
    return std::exchange(on_, false);
  }
 private:
  std::mutex m_;
  std::condition_variable c_;
  bool on_ = false;
};
class Mutex final : public platform::Mutex {
 public:
  void lock() override { m_.lock(); }
  void unlock() override { m_.unlock(); }
 private:
  std::mutex m_;
};
class Tasks final : public platform::Tasks {
 public:
  void start(const char*, platform::Priority, size_t, std::function<void()> body) override { std::thread(std::move(body)).detach(); }
  std::unique_ptr<platform::Signal> signal() override { return std::make_unique<Signal>(); }
  std::unique_ptr<platform::Mutex> mutex() override { return std::make_unique<Mutex>(); }
  void sleep(int64_t ms) override { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
};

// Parts that do not answer: false, empty or nothing, and at once.
class Panel final : public platform::Panel {
  bool show(const gfx::Canvas&, platform::Refresh) override { return false; }
  void sleep() override {}
};
class Buttons final : public platform::Buttons {
  bool poll(platform::ButtonEdge&) override { return false; }
  void onEdge(std::function<void()>) override {}
};
class Light final : public platform::Light {
  void set(bool) override {}
};
class Audio final : public platform::Audio {
  bool openOutput(int) override { return false; }
  size_t write(const int16_t*, size_t) override { return 0; }
  void drain() override {}
  void closeOutput() override {}
  bool openInput() override { return false; }
  size_t read(int16_t*, size_t) override { return 0; }
  uint32_t lost() override { return 0; }
  void closeInput() override {}
};
class Card final : public platform::Card {
  bool open(platform::CardInfo&) override { return false; }
  void close() override {}
  bool read(uint32_t, uint8_t*, uint32_t) override { return false; }
  bool write(uint32_t, const uint8_t*, uint32_t) override { return false; }
  bool flush() override { return false; }
};
class Store final : public platform::Store {
  bool get(const char* key, std::string& value) override {
    const auto i = values_.find(key);
    if (i != values_.end()) value = i->second;
    return i != values_.end();
  }
  bool set(const char* key, std::string_view value) override { return values_[key] = value, true; }
  bool remove(const char* key) override { return values_.erase(key), true; }
  bool eraseAll() override { return values_.clear(), true; }
  std::map<std::string, std::string> values_;       // forgotten at power-off: a real board needs flash here
};
class Power final : public platform::Power {
  platform::Wake wake() override { return platform::Wake::PowerOn; }
  platform::PowerState read() override { return {}; }
  [[noreturn]] void sleep(int64_t) override { throw PowerOff(); }
  [[noreturn]] void restart() override { throw PowerOff(); }
  std::string missing() override { return "screen"; }
};
class Wifi final : public platform::Wifi {
  std::vector<platform::Network> scan() override { return {}; }
  platform::Join join(const std::string&, const std::string&) override { return platform::Join::Error; }
  void cancel() override {}
  void expect() override {}
  void leave() override {}
  platform::Link link() override { return {}; }
  bool networkTime(int64_t&) override { return false; }
};
class Net final : public platform::Net {
  std::unique_ptr<platform::Stream> connect(const std::string&, int, bool, int64_t) override { return nullptr; }
  std::unique_ptr<platform::Listener> listen(int) override { return nullptr; }
  bool announce(const std::string&, int) override { return false; }
  void hush() override {}
};
class Bluetooth final : public platform::Bluetooth {
  bool start(const std::string&, platform::BluetoothEvents&) override { return false; }
  void stop() override {}
  void allowPairing(bool) override {}
  void calm(bool) override {}
  bool notify(int, platform::Characteristic, std::string_view) override { return false; }
  bool linked(int) override { return false; }
  int payload(int) override { return 20; }
  bool forgetAll() override { return true; }
};

class Board final : public platform::Board {
 public:
  platform::Clock& clock() override { return clock_; }
  platform::Tasks& tasks() override { return tasks_; }
  platform::Panel& panel() override { return panel_; }
  platform::Buttons& buttons() override { return buttons_; }
  platform::Light& light() override { return light_; }
  platform::Audio& audio() override { return audio_; }
  platform::Card& card() override { return card_; }
  platform::Store& store() override { return store_; }
  platform::Power& power() override { return power_; }
  platform::Wifi& wifi() override { return wifi_; }
  platform::Net& net() override { return net_; }
  platform::Bluetooth& bluetooth() override { return bluetooth_; }
  platform::MemoryState memory() override { return {}; }
  uint32_t random() override { return std::random_device()(); }
  void* allocate(size_t bytes) override { return std::malloc(bytes); }
  void log(std::string_view) override {}

 private:
  Clock clock_;
  Tasks tasks_;
  Panel panel_;
  Buttons buttons_;
  Light light_;
  Audio audio_;
  Card card_;
  Store store_;
  Power power_;
  Wifi wifi_;
  Net net_;
  Bluetooth bluetooth_;
};
}  // namespace

platform::Board& board() {
  static Board b;
  return b;
}

}  // namespace stub
