#include <algorithm>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <cstring>

#include "boards/waveshare_154/idf/parts.h"
#include "boards/waveshare_154/logic/identity.h"
#include "esp_crt_bundle.h"
#include "esp_tls.h"
#include "lwip/dns.h"
#include "lwip/sockets.h"
#include "lwip/tcpip.h"
#include "mdns.h"

namespace w154 {
namespace {
int64_t now() { return clock().ms(); }

// 1: ready, 0: time over, -1: error
int waitFor(int fd, bool writing, int64_t ms) {
  fd_set set;
  FD_ZERO(&set);
  FD_SET(fd, &set);
  ms = std::max<int64_t>(ms, 0);
  timeval t = {time_t(ms / 1000), suseconds_t(ms % 1000 * 1000)};
  return select(fd + 1, writing ? nullptr : &set, writing ? &set : nullptr, nullptr, &t);
}
void prepare(int fd) {
  fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
  const int on = 1;
  setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);    // headers and small answers leave at once
}

class Socket : public platform::Stream {
 public:
  explicit Socket(int fd) : fd_(fd) { prepare(fd); }
  ~Socket() override { if (fd_ >= 0) ::close(fd_); }
  int read(void* data, size_t size, int64_t limitMs) override {
    for (const int64_t until = now() + limitMs;;) {
      if (closed_) return -1;
      bool writing = false;
      const int n = receive(data, size, writing);
      if (n != kAgain) return n;
      if (waitFor(fd_, writing, until - now()) <= 0) return -1;
    }
  }
  bool write(const void* data, size_t size, int64_t limitMs) override {
    const char* p = static_cast<const char*>(data);
    for (const int64_t until = now() + limitMs; size;) {
      if (closed_) return false;
      bool writing = true;
      const int n = send(p, size, writing);
      if (n > 0) {
        p += n, size -= size_t(n);
      } else if (n != kAgain || waitFor(fd_, writing, until - now()) <= 0) {
        return false;
      }
    }
    return true;
  }
  // Wakes a waiting task with an error; the connection itself is freed by the owner's task, in the destructor.
  void close() override {
    closed_ = true;
    shutdown(fd_, SHUT_RDWR);
  }

 protected:
  static constexpr int kAgain = -2;
  virtual int receive(void* data, size_t size, bool&) {
    const int n = recv(fd_, data, size, 0);
    return n >= 0 ? n : errno == EWOULDBLOCK || errno == EAGAIN ? kAgain : -1;
  }
  virtual int send(const void* data, size_t size, bool&) {
    const int n = ::send(fd_, data, size, 0);
    return n >= 0 ? n : errno == EWOULDBLOCK || errno == EAGAIN ? kAgain : -1;
  }
  int fd_;
  std::atomic<bool> closed_{false};
};

class SecureSocket final : public Socket {
 public:
  SecureSocket(esp_tls_t* tls, int fd) : Socket(fd), tls_(tls) {}
  ~SecureSocket() override {
    esp_tls_conn_destroy(tls_);
    fd_ = -1;                                                  // closed by the line above
  }

 protected:
  int receive(void* data, size_t size, bool& writing) override { return result(esp_tls_conn_read(tls_, data, size), writing); }
  int send(const void* data, size_t size, bool& writing) override { return result(esp_tls_conn_write(tls_, data, size), writing); }

 private:
  static int result(ssize_t n, bool& writing) {
    if (n >= 0) return int(n);
    if (n != ESP_TLS_ERR_SSL_WANT_READ && n != ESP_TLS_ERR_SSL_WANT_WRITE) return -1;
    writing = n == ESP_TLS_ERR_SSL_WANT_WRITE;
    return kAgain;
  }
  esp_tls_t* tls_;
};

// The usual name lookup has no time limit of its own. This one asks the resolver directly; a late answer finds its own
// copy of the state and does no harm. The answer stays in the resolver's cache for the connection that follows.
bool resolve(const std::string& host, int64_t limitMs, ip4_addr_t& address) {
  struct Query {
    std::string host;
    std::unique_ptr<platform::Signal> done = tasks().signal();
    ip_addr_t address = {};
    bool ok = false;
  };
  auto query = std::make_shared<Query>();
  query->host = host;
  static constexpr auto found = [](const char*, const ip_addr_t* a, void* p) {
    std::unique_ptr<std::shared_ptr<Query>> q(static_cast<std::shared_ptr<Query>*>(p));
    if (a) (*q)->address = *a, (*q)->ok = true;
    (*q)->done->set();
  };
  auto* mine = new std::shared_ptr<Query>(query);
  const err_t sent = tcpip_callback([](void* p) {
    auto& q = *static_cast<std::shared_ptr<Query>*>(p);
    const err_t e = dns_gethostbyname_addrtype(q->host.c_str(), &q->address, found, p, LWIP_DNS_ADDRTYPE_IPV4);
    if (e != ERR_INPROGRESS) found(nullptr, e == ERR_OK ? &q->address : nullptr, p);
  }, mine);
  if (sent != ERR_OK) {
    delete mine;
    return false;
  }
  if (!query->done->wait(limitMs) || !query->ok) return false;
  address = *ip_2_ip4(&query->address);
  return true;
}

class Port final : public platform::Listener {
 public:
  explicit Port(int fd) : fd_(fd) {}
  ~Port() override { close(); }
  // Waits in short steps, because closing a listening socket does not wake a task that waits on it.
  std::unique_ptr<platform::Stream> accept(int64_t limitMs) override {
    const int64_t until = now() + limitMs;
    do {
      {
        platform::Lock l(*lock_);
        if (fd_ < 0) return nullptr;
        if (waitFor(fd_, false, std::min<int64_t>(until - now(), 100)) > 0) {
          const int fd = ::accept(fd_, nullptr, nullptr);
          if (fd >= 0) return std::make_unique<Socket>(fd);
        }
      }
      tasks().sleep(1);                                        // or this task takes the lock again before another gets it
    } while (now() < until);
    return nullptr;
  }
  void close() override {
    platform::Lock l(*lock_);
    if (fd_ >= 0) ::close(fd_);
    fd_ = -1;
  }

 private:
  std::unique_ptr<platform::Mutex> lock_ = tasks().mutex();
  int fd_;
};

class Network final : public platform::Net {
 public:
  std::unique_ptr<platform::Stream> connect(const std::string& host, int port, bool encrypted, int64_t limitMs) override {
    const int64_t until = now() + limitMs;
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_port = htons(uint16_t(port));
    ip4_addr_t ip;
    if (!resolve(host, limitMs, ip)) return nullptr;
    if (encrypted) return secure(host, port, until - now());
    a.sin_addr.s_addr = ip.addr;
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return nullptr;
    auto s = std::make_unique<Socket>(fd);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0) return s;
    int error = errno;
    socklen_t n = sizeof error;
    if (error != EINPROGRESS || waitFor(fd, true, until - now()) <= 0) return nullptr;
    getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &n);
    if (error) return nullptr;
    return s;
  }
  std::unique_ptr<platform::Listener> listen(int port) override {
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return nullptr;
    auto p = std::make_unique<Port>(fd);
    const int on = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_port = htons(uint16_t(port));
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) || ::listen(fd, 4)) return nullptr;
    return p;
  }
  bool announce(const std::string& instance, int port) override {
    platform::Lock l(*lock_);
    end();
    if (mdns_init() != ESP_OK) return false;
    announced_ = true;
    const std::string name = announcedName(identity(), instance);
    std::string host;                                          // "Ideas Recorder A1B2C3" becomes ideas-recorder-a1b2c3
    for (char c : name) host += isalnum(uint8_t(c)) ? char(tolower(uint8_t(c))) : '-';
    if (mdns_hostname_set(host.c_str()) == ESP_OK &&
        mdns_service_add(name.c_str(), identity().bonjourType, "_tcp", uint16_t(port), nullptr, 0) == ESP_OK) return true;
    end();
    return false;
  }
  void hush() override {
    platform::Lock l(*lock_);
    end();
  }

 private:
  static std::unique_ptr<platform::Stream> secure(const std::string& host, int port, int64_t ms) {
    esp_tls_t* tls = esp_tls_init();
    if (!tls || ms <= 0) {
      if (tls) esp_tls_conn_destroy(tls);
      return nullptr;
    }
    esp_tls_cfg_t c = {};
    c.crt_bundle_attach = esp_crt_bundle_attach;               // checks chain, name and, with a set clock, dates
    c.timeout_ms = int(ms);
    int fd = -1;
    if (esp_tls_conn_new_sync(host.c_str(), int(host.size()), port, &c, tls) != 1 || esp_tls_get_conn_sockfd(tls, &fd) != ESP_OK) {
      esp_tls_conn_destroy(tls);
      return nullptr;
    }
    return std::make_unique<SecureSocket>(tls, fd);
  }
  void end() {
    if (!announced_) return;
    mdns_service_remove_all();                                 // sends the goodbye message
    tasks().sleep(100);
    mdns_free();
    announced_ = false;
  }
  std::unique_ptr<platform::Mutex> lock_ = tasks().mutex();
  bool announced_ = false;
};
}  // namespace

platform::Net& net() {
  static Network n;
  return n;
}

}  // namespace w154
