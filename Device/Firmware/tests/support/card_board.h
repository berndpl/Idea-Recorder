// The smallest board on which the note library runs: a simulated card, a clock and real locks.
#pragma once
#include <cstdlib>
#include <mutex>
#include <vector>

#include "boards/sim/card.h"
#include "platform/platform.h"

namespace cardtest {

class Board final : public platform::Board, platform::Clock, platform::Tasks {
 public:
  explicit Board(sim::Image image) : disk(std::move(image)) {}
  ~Board() override { for (void* p : memory_) std::free(p); }
  sim::Card disk;
  int64_t now = 1893553445;                            // 2030-01-02T03:04:05Z
  bool clockSet = true;
  size_t allocated = 0;

  platform::Clock& clock() override { return *this; }
  platform::Tasks& tasks() override { return *this; }
  platform::Card& card() override { return disk; }
  void* allocate(size_t bytes) override {
    allocated += bytes;
    memory_.push_back(std::calloc(1, bytes));
    return memory_.back();
  }
  uint32_t random() override { return 4; }
  void log(std::string_view) override {}
  platform::MemoryState memory() override { return {}; }
  platform::Panel& panel() override { std::abort(); }
  platform::Buttons& buttons() override { std::abort(); }
  platform::Light& light() override { std::abort(); }
  platform::Audio& audio() override { std::abort(); }
  platform::Store& store() override { std::abort(); }
  platform::Power& power() override { std::abort(); }
  platform::Wifi& wifi() override { std::abort(); }
  platform::Net& net() override { std::abort(); }
  platform::Bluetooth& bluetooth() override { std::abort(); }

 private:
  class RealMutex final : public platform::Mutex {
   public:
    void lock() override { m_.lock(); }
    void unlock() override { m_.unlock(); }
   private:
    std::mutex m_;
  };
  int64_t ms() override { return 0; }
  bool utc(int64_t& seconds) override { seconds = now; return clockSet; }
  void setUtc(int64_t seconds) override { now = seconds, clockSet = true; }
  void start(const char*, platform::Priority, size_t, std::function<void()>) override { std::abort(); }
  std::unique_ptr<platform::Signal> signal() override { std::abort(); }
  std::unique_ptr<platform::Mutex> mutex() override { return std::make_unique<RealMutex>(); }
  void sleep(int64_t) override {}
  std::vector<void*> memory_;
};

}  // namespace cardtest
