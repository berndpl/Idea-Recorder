#include "boards/sim/world.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <limits>

namespace sim {

using Clock = std::chrono::steady_clock;
constexpr int64_t kNever = std::numeric_limits<int64_t>::max() / 4;
static int64_t realUs() {
  return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now().time_since_epoch()).count();
}

struct World::Task {
  std::string name;
  int priority = 0;
  std::thread thread;
  std::condition_variable go;
  bool mine = false, done = false;                 // mine: holds the baton
  int64_t until = 0;                               // runs again at this time, or when woken
  uint64_t order = 0;
  const std::function<bool()>* outside = nullptr;
  bool silent = false;
};
static thread_local World::Task* self = nullptr;

World::World(bool real) : real_(real), began_(realUs()) {}
World::~World() { kill(); }

int64_t World::us() {
  if (real_) return realUs() - began_;
  return now_;
}

void World::check() {
  // While a task unwinds, destructors may still call the board. They get a dead board, not a second exception.
  if (dying_ && !std::uncaught_exceptions()) throw PowerLost{};
}

void World::boot(std::function<void()> main) {
  kill();
  dying_ = false, alive_ = true;
  start("app", platform::Priority::Normal, std::move(main));
}

void World::start(const char* name, platform::Priority p, std::function<void()> body) {
  auto owned = std::make_unique<Task>();
  Task* t = owned.get();
  t->name = name, t->priority = int(p);
  std::unique_lock lock(m_);
  t->until = now_, t->order = ++turn_;
  tasks_.push_back(std::move(owned));
  t->thread = std::thread([this, t, body = std::move(body)] {
    self = t;
    if (!real_) {
      std::unique_lock l(m_);
      t->go.wait(l, [&] { return t->mine; });
    }
    try {
      check();
      body();
    } catch (const PowerLost&) {
    }
    std::unique_lock l(m_);
    t->done = true, t->mine = false;
    if (baton_ == t) baton_ = nullptr;
    driver_.notify_all();
  });
}

World::Task* World::pick() {
  Task* best = nullptr;
  for (const auto& t : tasks_)
    if (!t->done && t->until <= now_ &&
        (!best || t->priority > best->priority || (t->priority == best->priority && t->order < best->order)))
      best = t.get();
  return best;
}

void World::run(int64_t us) {
  if (real_) {
    const int64_t end = realUs() + us;
    std::unique_lock lock(m_);
    while (alive_ && !dying_ && realUs() < end) all_.wait_for(lock, std::chrono::microseconds(std::min<int64_t>(end - realUs(), 20000)));
    lock.unlock();
    if (dying_) kill();
    return;
  }
  std::unique_lock lock(m_);
  const int64_t end = now_ + us;
  while (alive_ && !dying_) {
    Task* t = pick();
    if (!t) {
      int64_t next = kNever;
      bool outside = false;
      for (const auto& x : tasks_) {
        if (x->done) continue;
        if (x->until < next) next = x->until;
        if (x->outside && !x->silent) outside = true;
      }
      if (outside) {
        // Something real, such as a local server, may still answer: give it a moment before time jumps. After one full
        // moment without an answer, short ones do until something comes; the radio looks every 5 ms at a silent station.
        const int64_t give = realUs() + (quiet_ ? 20000 : 400000);
        bool answered = false;
        while (!answered && realUs() < give) {
          for (const auto& x : tasks_)
            if (!x->done && x->outside && (*x->outside)()) x->until = now_, x->order = ++turn_, answered = true;
          if (!answered) {
            lock.unlock();
            std::this_thread::sleep_for(std::chrono::microseconds(200));
            lock.lock();
          }
        }
        quiet_ = !answered;
        if (!answered) for (const auto& x : tasks_) if (x->outside) x->silent = true;
        continue;
      }
      if (next > end) { now_ = end; return; }
      now_ = next;
      for (const auto& x : tasks_)
        if (!x->done && x->outside && (*x->outside)()) x->until = now_;
      continue;
    }
    baton_ = t, t->mine = true;
    t->go.notify_one();
    const bool back = driver_.wait_for(lock, std::chrono::seconds(10), [&] { return baton_ == nullptr; });
    if (!back) {
      std::fprintf(stderr, "simulator: task %s ran for 10 s without giving way\n", t->name.c_str());
      std::abort();
    }
  }
  lock.unlock();
  if (dying_) kill();
}

void World::skip(int64_t us) {
  if (!real_) { now_ += us; return; }
  std::this_thread::sleep_for(std::chrono::microseconds(us));
}

void World::block(int64_t until) {
  std::unique_lock lock(m_);
  Task* t = self;
  t->until = until, t->order = ++turn_;
  t->mine = false, baton_ = nullptr;
  driver_.notify_all();
  t->go.wait(lock, [&] { return t->mine; });
}

void World::wake(Task* t) {
  if (t->until > now_) t->until = now_, t->order = ++turn_;
}

void World::sleep(int64_t us) {
  check();
  if (us < 0) us = 0;
  if (dying_) return;
  if (real_) {
    std::unique_lock lock(m_);
    all_.wait_for(lock, std::chrono::microseconds(us), [&] { return dying_.load(); });
    lock.unlock();
  } else if (self) {
    block(now_ + us);
  }
  check();
}

void World::off() {
  {
    std::unique_lock lock(m_);
    dying_ = true;
    all_.notify_all();
    driver_.notify_all();
  }
  throw PowerLost{};
}

void World::kill() {
  std::unique_lock lock(m_);
  if (tasks_.empty()) { alive_ = false; return; }
  dying_ = true;
  all_.notify_all();
  // Each task is let go once; its next call to the board throws and it unwinds.
  for (size_t i = 0; i < tasks_.size(); i++) {
    Task* t = tasks_[i].get();
    if (real_) {
      lock.unlock();
      if (t->thread.joinable()) t->thread.join();
      lock.lock();
      continue;
    }
    while (!t->done) {
      baton_ = t, t->mine = true;
      t->go.notify_one();
      driver_.wait(lock, [&] { return baton_ == nullptr; });
    }
    lock.unlock();
    if (t->thread.joinable()) t->thread.join();
    lock.lock();
  }
  tasks_.clear();
  alive_ = false, dying_ = false, baton_ = nullptr;
}

std::string World::where() {
  std::unique_lock lock(m_);
  std::string s;
  for (const auto& t : tasks_)
    s += t->name + (t->done ? " ended" : t->until >= kNever ? " waits for a signal" : " until " + std::to_string(t->until / 1000) + " ms") + "\n";
  return s;
}

bool World::external(int64_t limitUs, const std::function<bool()>& ready, bool expected) {
  check();
  if (dying_) return false;
  if (real_ || !self) {
    const int64_t end = realUs() + limitUs;
    while (!ready()) {
      if (realUs() >= end) return false;
      std::this_thread::sleep_for(std::chrono::microseconds(300));
      check();
      if (dying_) return false;
    }
    return true;
  }
  if (ready()) return true;
  {
    std::unique_lock lock(m_);
    self->outside = &ready, self->silent = !expected;
  }
  block(now_ + limitUs);
  {
    std::unique_lock lock(m_);
    self->outside = nullptr;
  }
  check();
  return !dying_ && ready();
}

// ---- Signals and locks -----------------------------------------------------

struct FastSignal final : platform::Signal {
  explicit FastSignal(World& w) : w_(w) {}
  void set() override {
    std::unique_lock lock(w_.m_);
    set_ = true;
    if (waiter_) w_.wake(waiter_);
  }
  bool wait(int64_t ms) override {
    w_.check();
    if (w_.dying_) return false;
    if (!set_ && ms != 0) {
      waiter_ = self;
      w_.block(ms < 0 || ms > 1000000000 ? kNever : w_.now_ + ms * 1000);
      waiter_ = nullptr;
      w_.check();
    }
    const bool was = set_;
    set_ = false;
    return was;
  }
  World& w_;
  World::Task* waiter_ = nullptr;
  bool set_ = false;
};

struct FastMutex final : platform::Mutex {
  explicit FastMutex(World& w) : w_(w) {}
  // Only one task runs at a time, but a task may be put aside while it holds the lock.
  void lock() override {
    while (owner_ && owner_ != self) {
      if (w_.dying_) { w_.check(); return; }
      waiting_.push_back(self);
      w_.block(kNever);
    }
    owner_ = self, depth_++;
  }
  void unlock() override {
    if (owner_ != self || --depth_ > 0) return;
    owner_ = nullptr, depth_ = 0;
    bool above = false;
    {
      std::unique_lock lock(w_.m_);
      for (World::Task* t : waiting_) if (t) w_.wake(t), above = above || (self && t->priority > self->priority);
      waiting_.clear();
    }
    // As on the board: a more important task that waited goes first. Else a loop that locks again and again would keep
    // it out for as long as the loop lasts.
    if (above && !w_.dying_) w_.block(w_.now_);
  }
  World& w_;
  World::Task* owner_ = nullptr;
  int depth_ = 0;
  std::vector<World::Task*> waiting_;
};

struct RealSignal final : platform::Signal {
  explicit RealSignal(World& w) : w_(w) {}
  void set() override {
    std::lock_guard lock(m_);
    set_ = true;
    c_.notify_all();
  }
  bool wait(int64_t ms) override {
    const int64_t end = ms < 0 ? kNever : realUs() + ms * 1000;
    std::unique_lock lock(m_);
    while (!set_ && realUs() < end) {
      const int64_t left = std::min<int64_t>(end - realUs(), 20000);   // looks up often, so that power-off is noticed
      c_.wait_for(lock, std::chrono::microseconds(left > 0 ? left : 0));
      lock.unlock();
      w_.check();
      lock.lock();
    }
    const bool was = set_;
    set_ = false;
    return was;
  }
  World& w_;
  std::mutex m_;
  std::condition_variable c_;
  bool set_ = false;
};
struct RealMutex final : platform::Mutex {
  explicit RealMutex(World& w) : w_(w) {}
  void lock() override { w_.check(), m_.lock(); }
  void unlock() override { m_.unlock(); }
  World& w_;
  std::recursive_mutex m_;
};

std::unique_ptr<platform::Signal> World::signal() {
  if (real_) return std::make_unique<RealSignal>(*this);
  return std::make_unique<FastSignal>(*this);
}
std::unique_ptr<platform::Mutex> World::mutex() {
  if (real_) return std::make_unique<RealMutex>(*this);
  return std::make_unique<FastMutex>(*this);
}

}  // namespace sim
