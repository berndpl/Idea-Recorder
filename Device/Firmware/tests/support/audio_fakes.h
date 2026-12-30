// A board and a note library for tests of sound and recording, on real threads. Time can run faster than life.
#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <thread>

#include "core/audio/wav.h"
#include "platform/platform.h"
#include "services/library.h"

namespace fake {

struct PowerOff {};                                // ends the endless tasks of a board that is taken down
inline thread_local bool onBoard = false;

class Time : public platform::Clock {
 public:
  explicit Time(double speed) : speed_(speed) {}
  int64_t ms() override { return int64_t(us() / 1000); }
  double us() { return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start_).count() * speed_; }
  bool utc(int64_t& s) override { s = utc_; return utc_ > 0; }
  void setUtc(int64_t s) override { utc_ = s; }
  std::chrono::duration<double, std::milli> real(double ms) const { return std::chrono::duration<double, std::milli>(ms / speed_); }
  void check() const { if (off && onBoard) throw PowerOff(); }
  void sleep(double ms) {                          // in slices, so that taking the board down is quick
    const double end = us() + ms * 1000;
    for (double left; check(), (left = end - us()) > 0;) std::this_thread::sleep_for(std::min(real(left / 1000), std::chrono::duration<double, std::milli>(5)));
  }
  std::atomic<bool> off{false};
 private:
  const std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
  double speed_;
  std::atomic<int64_t> utc_{0};
};

class Tasks : public platform::Tasks {
 public:
  explicit Tasks(Time& t) : time_(t) {}
  ~Tasks() override { end(); }
  void end() {
    time_.off = true;
    for (auto& t : threads_) t.join();
    threads_.clear();
  }
  void start(const char*, platform::Priority, size_t, std::function<void()> body) override {
    threads_.emplace_back([body = std::move(body)] {
      onBoard = true;
      try { body(); } catch (const PowerOff&) {}
    });
  }
  std::unique_ptr<platform::Signal> signal() override {
    struct S : platform::Signal {
      explicit S(Time& t) : time(t) {}
      void set() override { { std::lock_guard l(m); on = true; } cv.notify_one(); }
      bool wait(int64_t ms) override {
        const double end = time.us() + double(ms) * 1000;
        std::unique_lock l(m);
        for (double left; !on && (left = end - time.us()) > 0;) {
          time.check();
          cv.wait_for(l, std::min(time.real(left / 1000), std::chrono::duration<double, std::milli>(10)));
        }
        time.check();
        return std::exchange(on, false);
      }
      Time& time;
      std::mutex m;
      std::condition_variable cv;
      bool on = false;
    };
    return std::make_unique<S>(time_);
  }
  std::unique_ptr<platform::Mutex> mutex() override {
    struct M : platform::Mutex {
      void lock() override { m.lock(); }
      void unlock() override { m.unlock(); }
      std::mutex m;
    };
    return std::make_unique<M>();
  }
  void sleep(int64_t ms) override { time_.sleep(double(ms)); }
 private:
  Time& time_;
  std::vector<std::thread> threads_;
};

// Sound in the room: what the speaker plays is heard with the delay of its buffer, and the microphone hears it too.
class Audio : public platform::Audio {
 public:
  explicit Audio(Time& t) : time_(t) {}
  // Every position of the test signal can be told from every other one nearby, and it is loud.
  static int16_t signal(uint32_t i) { return int16_t(((i * 2654435761u) >> 17) - 16384); }

  bool openOutput(int rate) override {
    std::lock_guard l(m_);
    if (failOutput) return false;
    if (inputOpen_) overlap = true;
    time_.sleep(200);                              // the amplifier wakes
    rate_ = rate, outputOpen_ = true, until_ = time_.us(), opened++;
    return true;
  }
  size_t write(const int16_t* s, size_t n) override {
    if (!paced) { std::lock_guard l(m_); heard.insert(heard.end(), s, s + n); return n; }
    double wait;
    {
      std::lock_guard l(m_);
      if (!outputOpen_) { overlap = true; return 0; }
      const double now = time_.us();
      if (heard.empty() || until_ < now) starts.push_back(now);
      until_ = std::max(until_, now) + double(n) * 1e6 / rate_;
      heard.insert(heard.end(), s, s + n);
      wait = until_ - now - 60000;                 // a buffer of 60 ms
    }
    if (wait > 0) time_.sleep(wait / 1000);
    return n;
  }
  void drain() override {
    double wait;
    { std::lock_guard l(m_); wait = paced ? until_ - time_.us() : 0; }
    if (wait > 0) time_.sleep(wait / 1000);
  }
  void closeOutput() override {
    std::lock_guard l(m_);
    if (paced && time_.us() < until_) cut = true;
    outputOpen_ = false, closed++;
  }
  bool openInput() override {
    std::lock_guard l(m_);
    if (outputOpen_) overlap = true;
    if (failInput) return false;
    inputOpen_ = true, position_ = 0, inputAt_ = time_.us(), inputs++;
    return true;
  }
  size_t read(int16_t* out, size_t n) override {
    if (follow) while (position_ > follow->load() + 4 * 16000) time_.sleep(1);     // as fast as the card can take it
    else {
      const double wait = inputAt_ + double(position_ + n) * 1e6 / 16000 - time_.us();
      if (wait > 0) time_.sleep(wait / 1000);
    }
    time_.check();
    std::lock_guard l(m_);
    if (position_ >= failReadAt) return 0;
    const int leak = !heard.empty() && time_.us() < until_ ? 1000 : 0;
    for (size_t i = 0; i < n; i++) out[i] = int16_t((quiet ? 0 : signal(position_ + uint32_t(i))) + leak);
    position_ += uint32_t(n);
    return n;
  }
  uint32_t lost() override { return lostSamples; }
  void closeInput() override { std::lock_guard l(m_); inputOpen_ = false, given = position_; }

  std::vector<int16_t> all() { std::lock_guard l(m_); return heard; }
  void forget() { std::lock_guard l(m_); heard.clear(), starts.clear(); }

  std::atomic<bool> overlap{false}, cut{false}, failInput{false}, failOutput{false}, quiet{false}, paced{true};
  std::atomic<uint32_t> failReadAt{~0u}, lostSamples{0}, given{0};
  std::atomic<int> opened{0}, closed{0}, inputs{0};
  std::atomic<uint32_t>* follow = nullptr;
  std::vector<double> starts;                      // when sound began after silence; read when nothing plays
 private:
  Time& time_;
  std::mutex m_;
  std::vector<int16_t> heard;
  bool outputOpen_ = false, inputOpen_ = false;
  double until_ = 0, inputAt_ = 0;
  int rate_ = 16000;
  uint32_t position_ = 0;                          // of the reading thread, and under the lock where others look
};

class Power : public platform::Power {
 public:
  platform::Wake wake() override { return platform::Wake::PowerOn; }
  platform::PowerState read() override { return {millivolts, computer}; }
  [[noreturn]] void sleep(int64_t) override { std::abort(); }
  [[noreturn]] void restart() override { std::abort(); }
  std::string missing() override { return {}; }
  std::atomic<int> millivolts{4000};
  std::atomic<bool> computer{false};
};

class Board : public platform::Board {
 public:
  explicit Board(double speed = 1) : time(speed), tasks_(time), sound(time) {}
  ~Board() override { off(); }
  void off() { tasks_.end(); }                     // before the services on it go away
  platform::Clock& clock() override { return time; }
  platform::Tasks& tasks() override { return tasks_; }
  platform::Audio& audio() override { return sound; }
  platform::Power& power() override { return battery; }
  platform::Panel& panel() override { std::abort(); }
  platform::Buttons& buttons() override { std::abort(); }
  platform::Light& light() override { std::abort(); }
  platform::Card& card() override { std::abort(); }
  platform::Store& store() override { std::abort(); }
  platform::Wifi& wifi() override { std::abort(); }
  platform::Net& net() override { std::abort(); }
  platform::Bluetooth& bluetooth() override { std::abort(); }
  platform::MemoryState memory() override { return {}; }
  uint32_t random() override { return 4; }
  void* allocate(size_t bytes) override {
    if (bytes > room) return nullptr;
    room -= bytes, blocks_.push_back(std::make_unique<uint64_t[]>(bytes / 8 + 1));
    return blocks_.back().get();
  }
  void log(std::string_view) override {}
  Time time;
  size_t room = 8 << 20;
 private:
  std::vector<std::unique_ptr<uint64_t[]>> blocks_;
  Tasks tasks_;
 public:
  Audio sound;
  Power battery;
};

// Keeps finished notes in memory. A running recording is compared with the test signal sample by sample.
class Library : public services::Library {
 public:
  explicit Library(Board& b) : board_(b) {}
  struct Checkpoint { uint32_t samples; double us; };

  std::atomic<services::CardState> card{services::CardState::Ready};
  std::atomic<uint64_t> free{8ull << 30};
  std::atomic<uint32_t> appended{0}, wrong{0};     // wrong: samples that differ from the test signal
  std::atomic<uint32_t> failAppendAt{~0u}, failCheckpointAt{~0u};
  std::atomic<bool> failBegin{false}, failFinish{false}, failFailed{false}, failsAsFull{false};
  std::map<uint32_t, double> pauses;               // sample position -> ms that the card takes there
  double beginMs = 0;
  std::atomic<int> discarded{0}, readers{0};
  std::atomic<double> readPause{0};
  // Written by one recording at a time, read after its outcome was taken.
  std::vector<Checkpoint> checkpoints;
  std::vector<uint32_t> moments;
  std::vector<model::Note> notes;
  int64_t created = -1;
  std::map<uint32_t, std::string> files;           // WAV by note number; set before playing

  struct Rec : services::Recording {
    Rec(Library& l, uint32_t n) : lib(l), n_(n) {}
    ~Rec() override { if (!ended) lib.discarded++; }
    uint32_t number() const override { return n_; }
    bool append(const int16_t* s, size_t count) override {
      const uint32_t at = lib.appended;
      for (auto& [where, ms] : lib.pauses) if (where >= at && where < at + count) lib.board_.time.sleep(ms);
      if (at + count > lib.failAppendAt) {
        if (lib.failsAsFull) lib.free = 0;
        return false;
      }
      uint32_t bad = 0;
      for (size_t i = 0; i < count; i++) bad += s[i] != Audio::signal(at + uint32_t(i));
      lib.wrong += bad, lib.appended = at + uint32_t(count), lib.free -= count * 2;
      return true;
    }
    bool checkpoint() override {
      lib.checkpoints.push_back({lib.appended, lib.board_.time.us()});
      return lib.appended < lib.failCheckpointAt;
    }
    uint64_t freeBytes() override { return lib.free; }
    bool finish(const std::vector<uint32_t>& ms, model::Note& note) override {
      if (lib.failFinish) return false;
      lib.moments = ms;
      return end(note);
    }
    bool finishFailed(model::Note& note) override { return !lib.failFailed && end(note); }
    bool discard() override { ended = true, lib.discarded++; return true; }
    bool end(model::Note& note) {
      ended = true, note.number = n_, note.samples = lib.appended, note.created = lib.created;
      lib.notes.push_back(note);
      return true;
    }
    Library& lib;
    uint32_t n_;
    bool ended = false;
  };
  std::unique_ptr<services::Recording> record(int64_t utc) override {
    if (beginMs > 0) board_.time.sleep(beginMs);
    if (failBegin) return nullptr;
    created = utc, appended = 0, wrong = 0, checkpoints.clear(), moments.clear();
    return std::make_unique<Rec>(*this, ++last_);
  }
  bool enoughSpace() override { return free >= 10'000'000; }
  services::CardState state() override { return card; }

  std::unique_ptr<services::Reader> read(uint32_t number, services::Part) override {
    struct R : services::Reader {
      R(Library& l, const std::string& f) : lib(l), file(f) { lib.readers++; }
      ~R() override { lib.readers--; }
      uint32_t size() const override { return uint32_t(file.size()); }
      bool seek(uint32_t o) override { at = o; return o <= file.size(); }
      int read(void* to, size_t n) override {
        if (lib.readPause > 0 && at > 44) lib.board_.time.sleep(lib.readPause);
        if (at >= lib.failReadFrom) return -1;
        n = std::min({n, file.size() - at, size_t(1000)});   // short reads are allowed
        std::memcpy(to, file.data() + at, n), at += n;
        return int(n);
      }
      Library& lib;
      const std::string& file;
      size_t at = 0;
    };
    const auto f = files.find(number);
    if (f == files.end()) return nullptr;
    return std::make_unique<R>(*this, f->second);
  }
  std::atomic<size_t> failReadFrom{~size_t(0)};

  // Not needed here.
  services::CardState open() override { return card; }
  void close() override {}
  uint32_t count() override { return uint32_t(notes.size()); }
  uint32_t revision() override { return 0; }
  bool list(uint32_t, uint32_t, std::vector<model::Note>&) override { return false; }
  bool find(uint32_t, model::Note&, uint32_t*) override { return false; }
  bool readText(uint32_t, services::Part, std::string&, size_t) override { return false; }
  bool writeText(uint32_t, services::Part, std::string_view) override { return false; }
  bool update(const model::Note&) override { return false; }
  bool hide(uint32_t, bool) override { return false; }
  services::Removal remove(uint32_t, const int64_t*) override { return services::Removal::NotFound; }
  services::Removal removeAll(uint32_t) override { return services::Removal::Done; }
  bool eraseEverything() override { return false; }
  bool usage(services::Usage&) override { return false; }
  std::vector<services::Screenshot> screenshots() override { return {}; }
  std::unique_ptr<services::Reader> readScreenshot(const std::string&) override { return nullptr; }
  bool saveScreenshot(const std::string&, const uint8_t*, size_t) override { return false; }
  uint32_t nextScreenshot() override { return 1; }
  bool loadBlob(const char*, std::string&, size_t) override { return false; }
  bool saveBlob(const char*, std::string_view) override { return false; }

 private:
  Board& board_;
  uint32_t last_ = 0;
};

// Waits in real time for something another thread does.
template <class F> bool eventually(F&& f, int seconds = 60) {
  for (const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds); std::chrono::steady_clock::now() < end;) {
    if (f()) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return false;
}

}  // namespace fake
