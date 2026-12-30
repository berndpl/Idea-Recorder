// Simulated Wi-Fi: a table of networks with passwords, signal and faults. No radio is touched.
#pragma once
#include <atomic>
#include <mutex>
#include <string>
#include <vector>

#include "boards/sim/world.h"
#include "platform/platform.h"

namespace sim {

struct AccessPoint {
  std::string name, password;             // empty password: open
  int rssi = -50;
  bool inRange = true, silent = false;    // silent: takes the password and never gives an address
  bool hidden = false;                    // can be joined, is not listed
  int64_t joinMs = 0;
  std::string address = "192.168.7.20";
};

class Wifi : public platform::Wifi {
 public:
  Wifi(platform::Clock& clock, platform::Tasks& tasks) : clock_(clock), tasks_(tasks) {}
  std::vector<platform::Network> scan() override;
  platform::Join join(const std::string& name, const std::string& password) override;
  void cancel() override { cancelled_ = true; }
  void expect() override { cancelled_ = false; }
  void leave() override;
  platform::Link link() override;
  bool networkTime(int64_t& utc) override;

  void set(std::vector<AccessPoint> points);
  void drop();                            // the connection is lost, as if the access point went away
  std::vector<std::string> log();         // "scan", "join <name>", "leave", "time"; for the rules of section 4.8
  std::atomic<int64_t> scanMs{0}, time{0};  // time 0: the time server does not answer
  std::atomic<bool> radio{false};

 private:
  bool pass(int64_t ms);                  // false if cancelled meanwhile
  void note(std::string what) { const Aside own; std::lock_guard hold(lock_); log_.push_back(std::move(what)); }
  platform::Clock& clock_;
  platform::Tasks& tasks_;
  std::mutex lock_;
  std::vector<AccessPoint> points_;
  std::vector<std::string> log_;
  platform::Link link_;
  std::atomic<bool> cancelled_{false};
};

}  // namespace sim
