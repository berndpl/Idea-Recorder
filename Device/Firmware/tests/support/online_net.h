// Real sockets for the online tests. Every host name leads to a stand-in server on 127.0.0.1; a name without
// one cannot be reached, so no test can touch the real service.
#pragma once
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <csignal>
#include <map>

#include "platform/platform.h"

namespace standin {

class SocketNet : public platform::Net {
 public:
  struct Route { int port; bool encrypted; };
  std::map<std::string, Route> routes;
  std::vector<std::string> refused;               // names asked for without a route
  int speed = 1;                                  // simulated time per real time, for waits that end empty

  SocketNet() { std::signal(SIGPIPE, SIG_IGN); }
  std::unique_ptr<platform::Stream> connect(const std::string& host, int, bool encrypted, int64_t) override {
    const auto r = routes.find(host);
    if (r == routes.end() || r->second.encrypted != encrypted) return refused.push_back(host), nullptr;
    const int s = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET, a.sin_port = htons(uint16_t(r->second.port)), a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::connect(s, reinterpret_cast<sockaddr*>(&a), sizeof a)) return ::close(s), nullptr;
    fcntl(s, F_SETFL, O_NONBLOCK);
    return std::make_unique<S>(s, speed);
  }
  std::unique_ptr<platform::Listener> listen(int) override { return nullptr; }
  bool announce(const std::string&, int) override { return false; }
  void hush() override {}

 private:
  struct S : platform::Stream {
    int s, speed;
    S(int fd, int v) : s(fd), speed(v) {}
    ~S() override { ::close(s); }
    bool ready(short what, int64_t ms) { pollfd p{s, what, 0}; return ::poll(&p, 1, int(ms)) > 0; }
    int read(void* d, size_t n, int64_t limit) override {
      if (!ready(POLLIN, std::max<int64_t>(limit / speed, 1))) return -1;
      return int(::recv(s, d, n, 0));
    }
    bool write(const void* d, size_t n, int64_t) override {
      const char* p = static_cast<const char*>(d);
      while (n) {                                 // in real time: a busy machine is not a slow network
        if (!ready(POLLOUT, 5000)) return false;
        const ssize_t k = ::send(s, p, n, 0);
        if (k <= 0) return false;
        p += k, n -= size_t(k);
      }
      return true;
    }
    void close() override {}
  };
};

}  // namespace standin
