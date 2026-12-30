// A board of which only time, tasks, memory, sound and network exist, for the online tests.
// Time moves only when something waits, so half an hour of retries takes no time.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <mutex>

#include "platform/platform.h"

namespace standin {

class Clock : public platform::Clock {
 public:
  int64_t now = 1000, base = 1'900'100'000;
  bool set = true;
  int64_t ms() override { return now; }
  bool utc(int64_t& s) override { return s = base + now / 1000, set; }
  void setUtc(int64_t s) override { base = s - now / 1000, set = true; }
};

class Tasks : public platform::Tasks {
 public:
  explicit Tasks(Clock& c) : c_(c) {}
  std::vector<std::function<void()>> bodies;
  void start(const char*, platform::Priority, size_t, std::function<void()> b) override { bodies.push_back(std::move(b)); }
  std::unique_ptr<platform::Signal> signal() override {
    struct S : platform::Signal {
      Clock& c; bool on = false;
      explicit S(Clock& k) : c(k) {}
      void set() override { on = true; }
      bool wait(int64_t ms) override { return on ? (on = false, true) : (c.now += ms, false); }
    };
    return std::make_unique<S>(c_);
  }
  std::unique_ptr<platform::Mutex> mutex() override {
    struct M : platform::Mutex { std::mutex m; void lock() override { m.lock(); } void unlock() override { m.unlock(); } };
    return std::make_unique<M>();
  }
  void sleep(int64_t ms) override { c_.now += ms; }
 private:
  Clock& c_;
};

class Audio : public platform::Audio {
 public:
  explicit Audio(Clock& c) : c_(c) {}
  std::vector<int16_t> heard;
  int rate = 0;
  bool works = true;
  bool openOutput(int r) override { return rate = r, works; }
  size_t write(const int16_t* s, size_t n) override {
    heard.insert(heard.end(), s, s + n);
    c_.now += int64_t(n) * 1000 / (rate ? rate : 1);
    return n;
  }
  void drain() override {}
  void closeOutput() override { rate = 0; }
  bool openInput() override { return false; }
  size_t read(int16_t*, size_t) override { return 0; }
  uint32_t lost() override { return 0; }
  void closeInput() override {}
 private:
  Clock& c_;
};

// What a server does with one connection. Times are simulated.
struct Script {
  std::string reply;                              // everything the server sends
  int64_t delayMs = 200;                          // before the first byte
  size_t chunk = SIZE_MAX;                        // bytes per read, and the pause after each
  int64_t pauseMs = 0;
  bool closes = true;                             // false: silent after the reply
  std::function<size_t(int64_t)> sent;            // bytes sent so many ms after the first; unset: all at once
  int64_t first = -1;                             // when the first byte came
};
struct Seen { std::string host; int port = 0; bool encrypted = false; std::string head, body; uint32_t bodyBytes = 0; int64_t at = 0; };

class Net : public platform::Net {
 public:
  explicit Net(Clock& c) : c_(c) {}
  std::vector<Seen> seen;
  std::function<Script(const Seen&)> server;      // asked when the request is complete
  std::function<size_t(const Seen&)> cut;         // after how many uploaded bytes the connection breaks
  std::function<void()> onByte;                   // while an upload runs
  bool reachable = true, keepBodies = true;
  int64_t bytesPerSecond = 400'000;
  size_t open = 0;
  int64_t tick = 0;                               // waits shorter than this return at once, as with coarse system ticks

  std::unique_ptr<platform::Stream> connect(const std::string& host, int port, bool encrypted, int64_t limitMs) override {
    c_.now += reachable ? 100 : limitMs;
    seen.push_back({host, port, encrypted, "", "", 0, c_.now});
    if (!reachable) return nullptr;
    return std::make_unique<S>(*this, seen.size() - 1);
  }
  std::unique_ptr<platform::Listener> listen(int) override { return nullptr; }
  bool announce(const std::string&, int) override { return false; }
  void hush() override {}

 private:
  struct S : platform::Stream {
    Net& n; size_t i; Script s; bool complete = false, answered = false, broken = false; size_t at = 0, sent = 0, cutAt = SIZE_MAX; uint32_t length = 0;
    S(Net& net, size_t index) : n(net), i(index) { n.open++; }
    ~S() override { n.open--; }
    bool write(const void* d, size_t size, int64_t) override {
      if (broken) return false;
      Seen& q = n.seen[i];
      n.c_.now += int64_t(size) * 1000 / n.bytesPerSecond;
      std::string_view data(static_cast<const char*>(d), size);
      if (q.head.find("\r\n\r\n") == std::string::npos) {
        q.head += data;
        const size_t l = q.head.find("Content-Length: ");
        length = l == std::string::npos ? 0 : uint32_t(std::strtoul(q.head.c_str() + l + 16, nullptr, 10));
        if (n.cut) cutAt = n.cut(q);
      } else {
        q.bodyBytes += uint32_t(size);
        if (n.keepBodies) q.body += data;
        if (n.onByte) n.onByte();
      }
      sent += size;
      return !(broken = sent >= cutAt);
    }
    int read(void* d, size_t size, int64_t limit) override {
      if (broken) return -1;
      Seen& q = n.seen[i];
      if (!answered && q.bodyBytes >= length) answered = true, s = n.server ? n.server(q) : Script{};
      if (limit < n.tick) return -1;
      const int64_t wait = at == 0 ? s.delayMs : s.pauseMs;
      if (at >= s.reply.size() && s.closes) return 0;
      if (at >= s.reply.size() || wait > limit) return n.c_.now += limit, at == 0 ? s.delayMs -= limit : 0, -1;
      n.c_.now += wait;
      if (s.first < 0) s.first = n.c_.now;
      size_t there = s.reply.size() - at;
      if (s.sent) {
        const int64_t until = n.c_.now + limit;
        while (s.sent(n.c_.now - s.first) <= at) if (++n.c_.now > until) return -1;
        there = std::min(there, s.sent(n.c_.now - s.first) - at);
      }
      const size_t k = std::min({size, s.chunk, there});
      std::copy_n(s.reply.data() + at, k, static_cast<char*>(d));
      return at += k, int(k);
    }
    void close() override {}
  };
  Clock& c_;
};

class Board : public platform::Board {
 public:
  Clock time;
  Tasks work{time};
  Net network{time};
  Audio sound{time};
  std::vector<std::string> lines;
  ~Board() override { for (void* p : memory_) std::free(p); }
  platform::Clock& clock() override { return time; }
  platform::Tasks& tasks() override { return work; }
  platform::Net& net() override { return *net_; }
  platform::Audio& audio() override { return sound; }
  void useNet(platform::Net& n) { net_ = &n; }
  platform::Panel& panel() override { return none<platform::Panel>(); }
  platform::Buttons& buttons() override { return none<platform::Buttons>(); }
  platform::Light& light() override { return none<platform::Light>(); }
  platform::Card& card() override { return none<platform::Card>(); }
  platform::Store& store() override { return none<platform::Store>(); }
  platform::Power& power() override { return none<platform::Power>(); }
  platform::Wifi& wifi() override { return none<platform::Wifi>(); }
  platform::Bluetooth& bluetooth() override { return none<platform::Bluetooth>(); }
  platform::MemoryState memory() override { return {}; }
  uint32_t random() override { return 4; }
  void* allocate(size_t n) override { return memory_.emplace_back(std::malloc(n)); }
  void log(std::string_view l) override { lines.emplace_back(l); }
 private:
  template <class T> T& none() { std::puts("not part of this board"); std::abort(); }
  platform::Net* net_ = &network;
  std::vector<void*> memory_;
};

}  // namespace standin
