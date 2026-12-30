#include "boards/sim/net.h"

#include "boards/sim/world.h"

#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>

namespace sim {

namespace {
int64_t realMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
sockaddr_in loopback(int port) {
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons(uint16_t(port));
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  return a;
}
// Waits in short steps, so that close() from another task ends the wait without closing the descriptor under it.
bool ready(World* world, int fd, short what, int64_t limitMs, const std::atomic<bool>& closed, bool expected = true) {
  if (world && !world->real()) {
    const auto look = [&] {
      pollfd p{fd, what, 0};
      return closed || ::poll(&p, 1, 0) > 0;
    };
    return world->external(limitMs * 1000, look, expected) && !closed;
  }
  const int64_t end = realMs() + limitMs;
  for (;;) {
    if (closed) return false;
    if (world) world->check();                       // power-off is noticed also while waiting here
    const int64_t left = end - realMs();
    pollfd p{fd, what, 0};
    const int n = ::poll(&p, 1, int(std::clamp<int64_t>(left, 0, 20)));
    if (n > 0) return true;
    if (n < 0 && errno != EINTR) return false;
    if (left <= 0) return false;
  }
}

class PosixStream : public platform::Stream {
 public:
  PosixStream(World* world, int fd, std::string peer, int64_t cut, const std::atomic<bool>& stall) : world_(world), fd_(fd), peer_(std::move(peer)), cut_(cut), stall_(stall) {
    ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK);
    const int on = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
  }
  ~PosixStream() override {
    if (!closed_) ::shutdown(fd_, SHUT_WR);
    ::close(fd_);
  }
  int read(void* data, size_t size, int64_t limitMs) override {
    if (!ready(world_, fd_, POLLIN, limitMs, closed_)) return -1;
    const ssize_t n = ::recv(fd_, data, size, 0);
    return n < 0 ? -1 : int(n);
  }
  bool write(const void* data, size_t size, int64_t limitMs) override {
    const char* at = static_cast<const char*>(data);
    const auto time = [&] { return world_ && !world_->real() ? world_->us() / 1000 : realMs(); };
    const int64_t end = time() + limitMs;
    bool expected = true;                             // real time is given to the other side once, not at every turn
    while (size) {
      if (cut_ == 0) { close(); return false; }
      const int64_t left = end - time();
      if (left < 0) return false;
      if (stall_) {
        if (world_ && !world_->real()) world_->sleep(5000); else ::usleep(5000);
        if (closed_) return false;
        continue;
      }
      // In short turns: a stall switched on during a long wait must hold back this piece too.
      if (!ready(world_, fd_, POLLOUT, std::min<int64_t>(left, 100), closed_, expected)) {
        if (closed_ || left <= 100) return false;
        expected = false;
        continue;
      }
      const size_t most = cut_ > 0 ? std::min(size, size_t(cut_)) : size;
      const ssize_t n = ::send(fd_, at, most, 0);
      if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) continue;
      if (n <= 0) return false;
      at += n, size -= size_t(n), expected = true;
      if (cut_ > 0) cut_ -= n;
    }
    return true;
  }
  // The descriptor stays valid until the object ends, because another task may still use it.
  void close() override { if (!closed_.exchange(true)) ::shutdown(fd_, SHUT_RDWR); }

 private:
  World* const world_;
  const int fd_;
  const std::string peer_;
  int64_t cut_;
  const std::atomic<bool>& stall_;
  std::atomic<bool> closed_{false};
};
}  // namespace

class PosixListener : public platform::Listener {
 public:
  PosixListener(int fd, int devicePort, Net& net) : fd_(fd), port_(devicePort), net_(net) {}
  ~PosixListener() override { close(); ::close(fd_); }
  std::unique_ptr<platform::Stream> accept(int64_t limitMs) override {
    if (!ready(net_.world_, fd_, POLLIN, limitMs, closed_, false)) return nullptr;
    sockaddr_in from{};
    socklen_t size = sizeof from;
    const int fd = ::accept(fd_, reinterpret_cast<sockaddr*>(&from), &size);
    if (fd < 0) return nullptr;
    char text[INET_ADDRSTRLEN] = "";
    ::inet_ntop(AF_INET, &from.sin_addr, text, sizeof text);
    return std::make_unique<PosixStream>(net_.world_, fd, text, net_.faults.cutAfter, net_.faults.stall);
  }
  void close() override {
    if (closed_.exchange(true)) return;
    std::lock_guard hold(net_.lock_);
    net_.listening_.erase(port_);
    ::shutdown(fd_, SHUT_RDWR);
  }

 private:
  const int fd_, port_;
  Net& net_;
  std::atomic<bool> closed_{false};
};

std::unique_ptr<platform::Listener> Net::listen(int port) {
  const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) return nullptr;
  const int on = 1;
  ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
  ::fcntl(fd, F_SETFL, O_NONBLOCK);
  std::lock_guard hold(lock_);
  const auto mapped = listenMap_.find(port);
  sockaddr_in a = loopback(mapped == listenMap_.end() ? 0 : mapped->second);
  socklen_t size = sizeof a;
  if (::bind(fd, reinterpret_cast<sockaddr*>(&a), size) || ::listen(fd, 128) || ::getsockname(fd, reinterpret_cast<sockaddr*>(&a), &size)) {
    ::close(fd);
    return nullptr;
  }
  listening_[port] = listenMap_[port] = ntohs(a.sin_port);   // the same one when it opens again
  return std::make_unique<PosixListener>(fd, port, *this);
}

std::unique_ptr<platform::Stream> Net::connect(const std::string& host, int port, bool encrypted, int64_t limitMs) {
  int local = 0;
  {
    std::lock_guard hold(lock_);
    const auto to = hosts_.find(host + ":" + std::to_string(port));
    if (to != hosts_.end() && !faults.noRoute) local = to->second;
    const Aside own;
    log_.push_back({host, port, encrypted, local != 0});
  }
  if (!local) return nullptr;
  const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) return nullptr;
  // To the device the other side is a machine in the home network, not itself (REQ-DSH-4 refuses loopback).
  auto stream = std::make_unique<PosixStream>(world_, fd, "192.168.7.9", faults.cutAfter, faults.stall);
  const sockaddr_in a = loopback(local);
  if (::connect(fd, reinterpret_cast<const sockaddr*>(&a), sizeof a) && errno != EINPROGRESS) return nullptr;
  static const std::atomic<bool> open{false};
  int error = 0;
  socklen_t size = sizeof error;
  if (!ready(world_, fd, POLLOUT, limitMs, open) || ::getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &size) || error) return nullptr;
  return stream;
}

bool Net::announce(const std::string& instance, int port) {
  std::lock_guard hold(lock_);
  announced_ = instance + ":" + std::to_string(port);
  return true;
}
void Net::hush() { std::lock_guard hold(lock_); announced_.clear(); }
void Net::mapListen(int device, int local) { std::lock_guard hold(lock_); listenMap_[device] = local; }
void Net::mapHost(const std::string& host, int port, int local) { std::lock_guard hold(lock_); hosts_[host + ":" + std::to_string(port)] = local; }
int Net::localPort(int device) { std::lock_guard hold(lock_); const auto at = listening_.find(device); return at == listening_.end() ? 0 : at->second; }
std::vector<Outgoing> Net::outgoing() { std::lock_guard hold(lock_); return log_; }
std::string Net::announced() { std::lock_guard hold(lock_); return announced_; }

}  // namespace sim
