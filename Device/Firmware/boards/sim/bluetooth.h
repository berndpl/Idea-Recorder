// Simulated Bluetooth: phones connect over a local socket, as described in tests/contract/LINK.md.
// It applies the same rules as the real board: what an unpaired phone may do, and when pairing is allowed.
#pragma once
#include <atomic>
#include <deque>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "platform/platform.h"

namespace sim {

class Bluetooth : public platform::Bluetooth {
 public:
  explicit Bluetooth(platform::Clock& clock, int port = 0);   // 0: any free port
  ~Bluetooth() override;
  bool dead = false;                                          // the radio does not start
  int port() const { return port_; }                          // 0: could not listen
  void silence();                                  // for the board: stopped, and no callback is running any more
  void remember(const std::string& identity) { std::lock_guard hold(lock_); bonds_.insert(identity); }  // paired earlier
  int address();                                              // changes after three failed pairings in a row

  bool start(const std::string& name, platform::BluetoothEvents& events) override;
  void stop() override;
  void allowPairing(bool allowed) override { pairing_ = allowed; }
  void calm(bool on) override { calm_ = on; }
  bool calmed() const { return calm_; }
  bool pairingAllowed() const { return pairing_; }
  bool notify(int peer, platform::Characteristic c, std::string_view value) override;
  bool linked(int peer) override;
  int payload(int peer) override;
  bool forgetAll() override;

 private:
  struct Peer {
    int id, fd;
    std::string in, identity, out;
    std::deque<std::string> notes;                            // the radio's queue of notifications
    std::set<uint8_t> subscribed;
    bool paired = false, frozen = false, dead = false;
    int mtu = 23;
  };
  void run();
  void receive(int id, std::string bytes);
  void frame(int id, char type, std::string rest);
  Peer* find(int id);                                         // with lock_ held
  void push(int id, char type, const std::string& rest);
  void encrypt(int id);

  platform::Clock& clock_;
  int listener_ = -1, port_ = 0, pipe_[2] = {-1, -1};
  std::mutex lock_;
  std::mutex calls_;                               // held while events are called
  std::string name_;
  platform::BluetoothEvents* events_ = nullptr;
  std::vector<Peer> peers_;
  std::set<std::string> bonds_;
  int next_ = 1, failures_ = 0, address_ = 1;
  int64_t moved_ = -1;                                        // when the address changed
  std::atomic<bool> pairing_{false}, ending_{false};
  std::atomic<bool> calm_{false};
  std::thread thread_;
};

}  // namespace sim
