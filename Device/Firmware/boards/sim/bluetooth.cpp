#include "boards/sim/bluetooth.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>

namespace sim {

using platform::Characteristic;

namespace {
constexpr size_t kQueue = 12;
constexpr uint8_t kFirst = 0xAA, kOk = 0, kNotPermitted = 3, kNotPaired = 5, kLength = 13;
uint8_t code(Characteristic c) { return uint8_t(kFirst + int(c)); }
bool readable(Characteristic c) { return c == Characteristic::SetupStatus || c == Characteristic::NearbyNetworks || c == Characteristic::Extension; }
bool writable(Characteristic c) { return c == Characteristic::SendNetwork || c == Characteristic::Commands || c == Characteristic::Extension; }
bool notifies(Characteristic c) { return c != Characteristic::SendNetwork && c != Characteristic::Commands; }
std::string pack(char type, const std::string& rest) {
  return std::string{type, char(rest.size() & 255), char(rest.size() >> 8)} + rest;
}
}  // namespace

Bluetooth::Bluetooth(platform::Clock& clock, int port) : clock_(clock) {
  listener_ = ::socket(AF_INET, SOCK_STREAM, 0);
  const int on = 1;
  ::setsockopt(listener_, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
  sockaddr_in a{};
  a.sin_family = AF_INET, a.sin_port = htons(uint16_t(port)), a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  socklen_t size = sizeof a;
  if (!::bind(listener_, reinterpret_cast<sockaddr*>(&a), size) && !::listen(listener_, 16) &&
      !::getsockname(listener_, reinterpret_cast<sockaddr*>(&a), &size) && !::pipe(pipe_)) {
    port_ = ntohs(a.sin_port);
    ::fcntl(pipe_[0], F_SETFL, O_NONBLOCK), ::fcntl(pipe_[1], F_SETFL, O_NONBLOCK);
    thread_ = std::thread([this] { run(); });
  }
}
Bluetooth::~Bluetooth() {
  ending_ = true;
  if (thread_.joinable()) (void)!::write(pipe_[1], "x", 1), thread_.join();
  for (Peer& p : peers_) ::close(p.fd);
  for (int fd : {listener_, pipe_[0], pipe_[1]}) if (fd >= 0) ::close(fd);
}

bool Bluetooth::start(const std::string& name, platform::BluetoothEvents& events) {
  if (dead) return false;
  std::lock_guard hold(lock_);
  name_ = name, events_ = &events;
  return port_ != 0;
}
void Bluetooth::stop() {
  std::lock_guard hold(lock_);
  events_ = nullptr;
  for (Peer& p : peers_) p.dead = true;
}
void Bluetooth::silence() {
  stop();
  std::lock_guard wait(calls_);                              // a callback that is running ends first
}
int Bluetooth::address() { std::lock_guard hold(lock_); return address_; }
Bluetooth::Peer* Bluetooth::find(int id) {
  for (Peer& p : peers_) if (p.id == id && !p.dead) return &p;
  return nullptr;
}
bool Bluetooth::linked(int id) { std::lock_guard hold(lock_); const Peer* p = find(id); return p && p->paired; }
int Bluetooth::payload(int id) { std::lock_guard hold(lock_); const Peer* p = find(id); return p ? std::min(512, p->mtu - 3) : 20; }
bool Bluetooth::forgetAll() {
  std::lock_guard hold(lock_);
  bonds_.clear();
  for (Peer& p : peers_) p.dead = true;
  return true;
}

bool Bluetooth::notify(int id, Characteristic c, std::string_view value) {
  {
    std::lock_guard hold(lock_);
    Peer* p = find(id);
    if (!p || value.size() > size_t(std::min(512, p->mtu - 3))) return false;
    if (!p->subscribed.count(code(c))) return true;            // sent, and nobody listens
    if (p->frozen || p->notes.size() >= kQueue) return false;
    p->notes.push_back(pack('N', std::string(1, char(code(c))) + std::string(value)));
  }
  (void)!::write(pipe_[1], "n", 1);
  return true;
}

void Bluetooth::push(int id, char type, const std::string& rest) {
  std::lock_guard hold(lock_);
  if (Peer* p = find(id)) p->out += pack(type, rest);
}

void Bluetooth::encrypt(int id) {
  platform::BluetoothEvents* events;
  {
    std::lock_guard hold(lock_);
    Peer* p = find(id);
    if (!p) return;
    p->paired = true, events = events_;
  }
  push(id, 'E', "\x01");
  push(id, 'T', "mtu"), push(id, 'T', "phy");                  // only now: earlier it disturbs pairing (5.7)
  if (events) events->paired(id, true);
}

void Bluetooth::frame(int id, char type, std::string rest) {
  platform::BluetoothEvents* events;
  bool paired;
  {
    std::lock_guard hold(lock_);
    Peer* p = find(id);
    if (!p) return;
    events = events_, paired = p->paired;
    if (type == 'I') p->identity = rest;
    if (type == 'M' && rest.size() == 2) p->mtu = std::clamp(uint8_t(rest[0]) | uint8_t(rest[1]) << 8, 23, 517);
    if (type == 'Z') p->frozen = rest == "\x01";
  }
  if (!events) return;
  const auto known = [&] { std::lock_guard hold(lock_); const Peer* p = find(id); return p && bonds_.count(p->identity); };
  if (type == 'I') return known() ? encrypt(id) : push(id, 'E', std::string(1, '\0'));
  if (type == 'M') {
    const int mtu = payload(id) == 512 ? 517 : payload(id) + 3;
    return push(id, 'm', {char(mtu & 255), char(mtu >> 8)});
  }
  if (type == 'P') {
    // Refused because Connect is closed is not a failure and is not counted (REQ-LOC-7).
    if (!pairing_) return push(id, 'p', "\x01");
    if (rest != "\x01") {
      {
        std::lock_guard hold(lock_);
        if (++failures_ >= 3 && (moved_ < 0 || clock_.ms() - moved_ >= 600000)) failures_ = 0, address_++, moved_ = clock_.ms();
      }
      push(id, 'p', "\x02");
      return events->paired(id, false);
    }
    {
      std::lock_guard hold(lock_);
      failures_ = 0;
      if (const Peer* p = find(id)) bonds_.insert(p->identity);
    }
    push(id, 'p', std::string(1, '\0'));
    return encrypt(id);
  }
  if (rest.empty() || uint8_t(rest[0]) < kFirst || uint8_t(rest[0]) > kFirst + 5) return;
  const auto c = Characteristic(uint8_t(rest[0]) - kFirst);
  const std::string value = rest.substr(1), name(1, rest[0]);
  const bool allowed = paired || c == Characteristic::SetupStatus;
  const auto status = [&](bool possible, size_t most) { return std::string(1, char(!possible ? kNotPermitted : !allowed ? kNotPaired : value.size() > most ? kLength : kOk)); };
  if (type == 'W') {
    const std::string s = status(writable(c), 512);
    if (s[0] == kOk) events->written(id, c, value);
    push(id, 'w', name + s);
  } else if (type == 'R') {
    const std::string s = status(readable(c), 0);
    push(id, 'r', name + s + (s[0] == kOk ? events->valueOf(id, c).substr(0, 512) : ""));
  } else if (type == 'C') {
    const std::string s = status(notifies(c), 1);
    push(id, 'c', name + s);
    std::lock_guard hold(lock_);
    if (Peer* p = find(id); p && s[0] == kOk) value == "\x01" ? (void)p->subscribed.insert(code(c)) : (void)p->subscribed.erase(code(c));
  }
}

void Bluetooth::receive(int id, std::string bytes) {
  {
    std::lock_guard hold(lock_);
    Peer* p = find(id);
    if (!p) return;
    bytes.insert(0, p->in), p->in.clear();
  }
  while (bytes.size() >= 3) {
    const size_t size = size_t(uint8_t(bytes[1]) | uint8_t(bytes[2]) << 8);
    if (bytes.size() < 3 + size) break;
    frame(id, bytes[0], bytes.substr(3, size));
    bytes.erase(0, 3 + size);
  }
  std::lock_guard hold(lock_);
  if (Peer* p = find(id)) p->in = std::move(bytes);
}

void Bluetooth::run() {
  while (!ending_) {
    std::vector<pollfd> fds{{pipe_[0], POLLIN, 0}, {listener_, POLLIN, 0}};
    std::vector<int> ids, gone;
    platform::BluetoothEvents* events;
    {
      std::lock_guard hold(lock_);
      events = events_;
      for (Peer& p : peers_) {
        while (!p.frozen && !p.notes.empty() && p.out.size() < 8192) p.out += p.notes.front(), p.notes.pop_front();
        fds.push_back({p.fd, short(POLLIN | (p.out.empty() ? 0 : POLLOUT)), 0});
        ids.push_back(p.id);
      }
    }
    ::poll(fds.data(), nfds_t(fds.size()), 200);
    std::lock_guard calling(calls_);
    char buffer[4096];
    while (::read(pipe_[0], buffer, sizeof buffer) > 0) {}
    for (size_t i = 0; i < ids.size(); i++) {
      const pollfd& f = fds[i + 2];
      if (f.revents & (POLLIN | POLLHUP | POLLERR)) {
        const ssize_t n = ::recv(f.fd, buffer, sizeof buffer, MSG_DONTWAIT);
        if (n > 0) receive(ids[i], std::string(buffer, size_t(n)));
        else {
          std::lock_guard hold(lock_);
          if (Peer* p = find(ids[i]); p && (n == 0 || errno != EAGAIN)) p->dead = true;
        }
      }
      if (f.revents & POLLOUT) {
        std::lock_guard hold(lock_);
        if (Peer* p = find(ids[i])) {
          const ssize_t n = ::send(p->fd, p->out.data(), p->out.size(), MSG_DONTWAIT);
          if (n > 0) p->out.erase(0, size_t(n));
        }
      }
    }
    if (fds[1].revents & POLLIN) {
      const int fd = ::accept(listener_, nullptr, nullptr);
      if (fd >= 0) {
        const int on = 1;
        ::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
        int id = 0;
        {
          std::lock_guard hold(lock_);
          events = events_;                                    // it may have started while we waited
        }
        if (events) {
          std::lock_guard hold(lock_);
          Peer p;
          p.id = id = next_++, p.fd = fd, p.out = pack('A', std::string(1, char(address_)) + name_);
          peers_.push_back(std::move(p));
        } else ::close(fd);                                    // not advertising: nobody can connect
        if (id) events->connected(id);
      }
    }
    {
      std::lock_guard hold(lock_);
      events = events_;                                      // stopped while we waited: tell nobody
      for (Peer& p : peers_) if (p.dead) gone.push_back(p.id), ::close(p.fd);
      std::erase_if(peers_, [](const Peer& p) { return p.dead; });
    }
    for (int id : gone) if (events) events->disconnected(id);
  }
}

}  // namespace sim
