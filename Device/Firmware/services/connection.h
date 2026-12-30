// The only user of the Wi-Fi radio: joins saved networks (REQ-NET), carries out Connect (spec 6.13), lists nearby
// networks, keeps the time, and announces the device while Wi-Fi sync is on.
#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/connect/connect.h"
#include "core/model/networks.h"
#include "platform/platform.h"
#include "services/device_settings.h"

namespace services {

enum class NetworkChange : uint8_t { Ok, Invalid, Full, Unknown, Last, Failed };

// For the screens. A copy of the truth at one moment.
struct ConnectionState {
  bool open = false;                                // Connect
  connect::Screen screen = connect::Screen::Waiting;
  connect::Trouble trouble = connect::Trouble::None;  // of Connect, with `name` the network it is about
  std::string name;
  bool appLinked = false;
  bool up = false;                                  // on Wi-Fi, with network and address
  std::string network, address;
  int rssi = 0;
  bool joining = false;                             // by itself, in the background
  connect::Trouble lastJoin = connect::Trouble::None;  // of the last automatic attempt; None after a success
  size_t saved = 0;
  bool announced = false;
};

class Connection {
 public:
  // What it tells the others, from its own task and from callers' tasks.
  struct Hooks {
    // To a peer, or connect::kEveryone. Called under the lock, so that order is kept: must only queue it.
    std::function<void(int peer, const std::string& status)> status;
    std::function<void()> nearby;                                      // the list of nearby networks changed
    std::function<void(bool on)> serve;                                // answer HTTP, or stop at once
    std::function<void()> changed;                                     // state() may differ
  };
  Connection(platform::Board& board, DeviceSettings& settings, SyncHost& host, int port);
  void hook(Hooks hooks) { hooks_ = std::move(hooks); }
  void start(size_t stackBytes = 4096);             // its task
  int64_t step();                                   // one piece of work; returns the time to wait, for tests without tasks

  // From the application. None of them waits for the radio.
  void open();
  void leave();
  void touched();                                   // a press while Connect is open
  void setSync(bool on);                            // the Wi-Fi sync setting
  void setLowBattery(bool low);
  void tryNow();                                    // the user chose something that needs Wi-Fi: no 5 minute pause
  void sleep();                                     // leaves Wi-Fi and closes Connect
  void forget();                                    // Reset: networks gone from memory and store
  ConnectionState state();
  // For the 5 minutes of Connect (REQ-CON-8), and whether a join or an answer is still due.
  int64_t lastSetupMs();
  bool settingUp();
  void watch();                                     // ends an attempt the radio never answered; call it every few seconds

  // From Bluetooth. The two getters are also called on the Bluetooth task and never wait for the store or the radio.
  void linked(int peer);
  void unlinked(int peer);
  void received(int peer, std::string_view nameAndPassword);
  std::string statusFor(int peer);
  std::string nearby();                             // names, one per line, strongest first (X-BLE-3)

  // From HTTP, only reachable while on Wi-Fi.
  NetworkChange save(std::string_view name, std::string_view password);
  NetworkChange remove(std::string_view name);
  std::vector<std::string> saved();

 private:
  struct Pending { uint32_t id; connect::Wanted wanted; };
  void happen(connect::Event event);                // runs the machine and carries out its actions
  void joinWanted(const Pending& p);
  void joinSaved();
  void look();
  void readTime();
  void showNearby(std::vector<platform::Network> found);
  platform::Join join(const std::string& name, const std::string& password, uint32_t id);
  bool keep(const model::Networks& next);           // to the store first, then in memory
  void radioOff();
  void serveOrHush();
  void changed() { if (hooks_.changed) hooks_.changed(); }

  platform::Board& board_;
  DeviceSettings& settings_;
  SyncHost& host_;
  const int port_;
  Hooks hooks_;
  std::unique_ptr<platform::Mutex> serving_;        // one switch of the server at a time; taken before lock_
  std::unique_ptr<platform::Mutex> lock_;           // guards everything below
  std::unique_ptr<platform::Mutex> quick_;          // guards status_ and nearby_, only while they are copied; taken last
  connect::Status status_;
  std::string nearby_;
  std::unique_ptr<platform::Signal> wake_;
  connect::Machine machine_;
  model::Networks networks_;
  std::optional<Pending> pending_;
  uint32_t lastId_ = 0, joiningId_ = 0;             // joiningId_: the request the radio works on
  int64_t deadline_ = 0;                            // of the active request
  int64_t nextJoin_ = 0, nextLook_ = 0, nextTime_ = 0, nextAnnounce_ = 0, lastSetup_ = 0;
  bool autoJoin_ = false;                           // the radio works on an automatic join
  bool up_ = false, radio_ = false, sync_ = true, low_ = false, asleep_ = false, announced_ = false, served_ = false;
  connect::Trouble lastJoin_ = connect::Trouble::None;
  platform::Link link_;
};

}  // namespace services
