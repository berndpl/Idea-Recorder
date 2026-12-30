// Network of the simulated board: real sockets, but only ever on 127.0.0.1. Nothing is announced to the Mac, and
// a host name is never looked up: outgoing connections go to the local ports of a table, or nowhere.
#pragma once
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "platform/platform.h"

namespace sim {

// Applied to connections made after they are set. A test sets them, the product never sees them.
struct Faults {
  std::atomic<int64_t> cutAfter{-1};     // bytes written by the device, then the connection breaks
  std::atomic<bool> stall{false};        // the other side takes no more bytes
  std::atomic<bool> noRoute{false};
};
struct Outgoing { std::string host; int port; bool encrypted; bool reached; };

class World;
class Net : public platform::Net {
 public:
  // With a world, waits for sockets fit into its time: idle waiting costs none, an expected answer gets a real moment.
  explicit Net(World* world = nullptr) : world_(world) {}
  std::unique_ptr<platform::Stream> connect(const std::string& host, int port, bool encrypted, int64_t limitMs) override;
  std::unique_ptr<platform::Listener> listen(int port) override;
  bool announce(const std::string& instance, int port) override;
  void hush() override;

  Faults faults;
  // The device listens on its real port numbers; here each is mapped to a free one. 0 lets the system choose.
  void mapListen(int devicePort, int localPort);
  int localPort(int devicePort);          // while listening, otherwise 0
  // Sends connections for host:port to 127.0.0.1:local, unencrypted: the stand-in servers speak plain text.
  void mapHost(const std::string& host, int port, int localPort);
  std::vector<Outgoing> outgoing();       // every attempt, also refused ones
  std::string announced();                // "name:port", or empty

 private:
  friend class PosixListener;
  World* const world_;
  std::mutex lock_;
  std::map<int, int> listenMap_, listening_;
  std::map<std::string, int> hosts_;
  std::vector<Outgoing> log_;
  std::string announced_;
};

}  // namespace sim
