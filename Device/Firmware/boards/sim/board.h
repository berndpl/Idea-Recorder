// The Mac as a Recorder. Everything that outlives a restart (card, settings, clock, battery, the picture on the
// glass) lives in Device; everything else is lost at power-off, as on the real board.
#pragma once
#include <atomic>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "boards/sim/bluetooth.h"
#include "boards/sim/card.h"
#include "boards/sim/net.h"
#include "boards/sim/wifi.h"
#include "boards/sim/world.h"
#include "platform/platform.h"

namespace sim {

// Durations of the panel: medians of the owner's Recorder (.local/References/Performance).
constexpr int64_t kPartialMs = 590, kFullMs = 2140, kPanelLimitMs = 5000;
constexpr int64_t kStartMs = 450;                  // from reset or wake to the first line of the application
constexpr int64_t kAudioWakeMs = 200;

struct Shown { int64_t startMs, endMs; platform::Refresh kind; gfx::Canvas picture; };
struct Lit { int64_t ms; bool on; };
struct Played { int64_t startMs; int rate; std::vector<int16_t> samples; };

class Panel final : public platform::Panel {
 public:
  explicit Panel(World& w) : w_(w) {}
  bool show(const gfx::Canvas& turned, platform::Refresh kind) override;
  void sleep() override { powered_ = false; }
  void boot() { failed_ = false, powered_ = false; }
  gfx::Canvas glass;                               // what a person sees, also while asleep
  std::vector<Shown> log;                          // cleared by whoever reads it
  std::atomic<int> count{0};
  int full = 0, partialOnCold = 0;      // partialOnCold: a mistake that leaves the old picture behind
  bool dead = false, keep = true;
  std::atomic<bool> busy{false};                     // a refresh is running
  std::mutex m;

 private:
  World& w_;
  bool failed_ = false, powered_ = false;
};

class Buttons final : public platform::Buttons {
 public:
  bool poll(platform::ButtonEdge& out) override;
  void onEdge(std::function<void()> wake) override;
  void push(platform::ButtonEdge e);
  void clear();
 private:
  std::mutex m_;
  std::deque<platform::ButtonEdge> edges_;
  std::function<void()> wake_;
};

class Audio final : public platform::Audio {
 public:
  explicit Audio(World& w) : w_(w) {}
  bool openOutput(int sampleRate) override;
  size_t write(const int16_t* samples, size_t count) override;
  void drain() override;
  void closeOutput() override;
  bool openInput() override;
  size_t read(int16_t* samples, size_t count) override;
  uint32_t lost() override { return lost_; }
  void closeInput() override { input_ = false, listening = false; }
  void boot() { output_ = input_ = false, lastSound_ = -1000000000, playedUntil_ = 0; }

  std::function<int16_t(uint64_t sample)> source;  // counted from the start of the world, so that gaps are visible
  int64_t failInputAfterUs = -1;                   // counted from openInput
  bool failOutput = false, keep = true;
  std::vector<Played> played;
  std::vector<int64_t> inputOpened;                // us
  bool capturing() const { return input_; }
  std::mutex m;

 private:
  World& w_;
  bool output_ = false, input_ = false;
  int rate_ = 16000;
  int64_t playedUntil_ = 0, lastSound_ = -1000000000, inputBegan_ = 0;
  uint64_t taken_ = 0;
  uint32_t lost_ = 0;
};

class Store final : public platform::Store {
 public:
  bool get(const char* key, std::string& value) override;
  bool set(const char* key, std::string_view value) override;
  bool remove(const char* key) override;
  bool eraseAll() override;
  std::map<std::string, std::string> values;
  int writes = 0;
  int cutAfter = -1;                               // power goes away at this write, counted down
  std::function<void()> cut;
  std::mutex m;
 private:
  bool step();
};

class Device final : public platform::Board {
 public:
  using App = std::function<void(platform::Board&)>;
  Device(App app, bool real = false);
  ~Device() override;

  // ---- Hands and surroundings ----
  void powerOn();                                  // first start
  void run(int64_t ms);                            // lets time pass: awake, asleep, restarting
  bool until(const std::function<bool()>& done, int64_t limitMs, int64_t stepMs = 10);
  void button(bool lower, bool down, bool bounce = true);
  void press(bool lower, int64_t holdMs = 60);     // and lets the time pass
  void pullPower();                                // battery out: stays off until powerOn()
  void restartNow();                               // reset button
  int64_t nowMs() { return world.us() / 1000; }
  bool awake() const { return state_ == State::Awake; }
  bool asleep() const { return state_ == State::Asleep; }
  int64_t wakesInMs() { return wakeAt_ ? (wakeAt_ - world.us()) / 1000 : 0; }  // 0: no timer
  void setUtc(int64_t utc) { utcBase_ = utc - world.us() / 1000000, utcSet_ = true; }
  void loseClock() { utcSet_ = false; }

  int millivolts = 4000;
  bool computer = false;
  bool clockStands = false, lowerStuck = false;    // the clock chip does not count; the lower button does nothing
  std::string lacking;                             // a missing capability
  size_t memoryLimit = 8u << 20;
  int starts = 0;
  std::vector<std::string> lines;                  // the log
  std::function<void(std::string_view)> onLine;
  bool printLog = false;

  World world;
  Panel panel_;
  Buttons buttons_;
  Audio audio_;
  Store store_;
  Card card_;
  Wifi wifi_;
  Net net_;
  Bluetooth bluetooth_;
  std::vector<Lit> lit;

  // ---- platform::Board ----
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
  platform::MemoryState memory() override;
  uint32_t random() override;
  void* allocate(size_t bytes) override;
  void keep(std::shared_ptr<void> p) override { kept_.push_back(std::move(p)); }
  void log(std::string_view line) override;

 private:
  enum class State { Off, Starting, Awake, Asleep };
  struct Clock final : platform::Clock {
    explicit Clock(Device& device) : d(device) {}
    int64_t ms() override { return (d.world.us() - d.bootedAt_) / 1000; }
    bool utc(int64_t& seconds) override;
    void setUtc(int64_t seconds) override { d.setUtc(seconds); }
    Device& d;
  };
  struct Tasks final : platform::Tasks {
    explicit Tasks(Device& device) : d(device) {}
    void start(const char* name, platform::Priority p, size_t, std::function<void()> body) override;
    std::unique_ptr<platform::Signal> signal() override { return d.world.signal(); }
    std::unique_ptr<platform::Mutex> mutex() override { return d.world.mutex(); }
    void sleep(int64_t ms) override { d.world.sleep(ms * 1000); }
    Device& d;
  };
  struct Light final : platform::Light {
    explicit Light(Device& device) : d(device) {}
    void set(bool on) override;
    Device& d;
  };
  struct Power final : platform::Power {
    explicit Power(Device& device) : d(device) {}
    platform::Wake wake() override { return d.wake_; }
    platform::PowerState read() override { return {d.millivolts, d.computer}; }
    [[noreturn]] void sleep(int64_t seconds) override;
    [[noreturn]] void restart() override;
    std::string missing() override { return d.lacking; }
    Device& d;
  };
  void start(platform::Wake why);
  void settle();                                   // what became of a device that stopped
  void release();
  App app_;
  Clock clock_{*this};
  Tasks tasks_{*this};
  Light light_{*this};
  Power power_{*this};
  State state_ = State::Off;
  platform::Wake wake_ = platform::Wake::PowerOn;
  int64_t bootedAt_ = 0, startAt_ = 0, wakeAt_ = 0, sleepFor_ = -1, utcBase_ = 0;
  bool utcSet_ = false, restarting_ = false, down_[2] = {};
  std::vector<std::shared_ptr<void>> kept_;
  std::vector<void*> blocks_;
  size_t used_ = 0;
  uint32_t seed_ = 0x2545F491;
  std::mutex m_;
};

// Invented speech: bursts of a tone with pauses, loud enough to be kept.
int16_t hum(uint64_t sample);
int16_t silence(uint64_t);
int16_t counter(uint64_t sample);                  // every sample differs from its neighbours: shows any gap or repeat

}  // namespace sim
