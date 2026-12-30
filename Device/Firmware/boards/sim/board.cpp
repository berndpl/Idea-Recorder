#include "boards/sim/board.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace sim {

using namespace platform;

// ---- Panel ------------------------------------------------------------------
bool Panel::show(const gfx::Canvas& turned, Refresh kind) {
  w_.check();
  if (failed_) return false;
  if (dead) {
    w_.sleep(kPanelLimitMs * 1000);
    failed_ = true;
    return false;
  }
  const int64_t start = w_.us() / 1000;
  if (kind == Refresh::Partial && !powered_) partialOnCold++;
  busy = true;
  w_.sleep((kind == Refresh::Full ? kFullMs : kPartialMs) * 1000);
  busy = false;
  std::lock_guard hold(m);
  powered_ = true;
  glass = turned;
  count++;
  if (kind == Refresh::Full) full++;
  if (keep) log.push_back({start, w_.us() / 1000, kind, turned});
  return true;
}

// ---- Buttons ----------------------------------------------------------------
bool Buttons::poll(ButtonEdge& out) {
  std::lock_guard hold(m_);
  if (edges_.empty()) return false;
  out = edges_.front();
  edges_.pop_front();
  return true;
}
void Buttons::onEdge(std::function<void()> wake) {
  std::lock_guard hold(m_);
  wake_ = std::move(wake);
}
void Buttons::push(ButtonEdge e) {
  std::function<void()> wake;
  {
    std::lock_guard hold(m_);
    edges_.push_back(e);
    wake = wake_;
  }
  if (wake) wake();
}
void Buttons::clear() {
  std::lock_guard hold(m_);
  edges_.clear();
  wake_ = nullptr;
}

// ---- Sound ------------------------------------------------------------------
bool Audio::openOutput(int sampleRate) {
  w_.check();
  if (failOutput) return false;
  if (w_.us() - lastSound_ > 1000000) w_.sleep(kAudioWakeMs * 1000);  // the amplifier wakes up after a quiet spell
  std::lock_guard hold(m);
  output_ = true, rate_ = sampleRate;
  playedUntil_ = w_.us();
  if (keep) played.push_back({w_.us() / 1000, sampleRate, {}});
  return true;
}
size_t Audio::write(const int16_t* samples, size_t count) {
  w_.check();
  if (!output_) return 0;
  if (failOutput) return 0;
  const int64_t now = w_.us();
  if (playedUntil_ < now) playedUntil_ = now;                      // it ran dry
  playedUntil_ += int64_t(count) * 1000000 / rate_;
  {
    std::lock_guard hold(m);
    if (keep && !played.empty()) played.back().samples.insert(played.back().samples.end(), samples, samples + count);
  }
  lastSound_ = playedUntil_;
  const int64_t ahead = playedUntil_ - now - 96000;                // about six buffers of 16 ms
  if (ahead > 0) w_.sleep(ahead);
  return count;
}
void Audio::drain() {
  const int64_t left = playedUntil_ - w_.us();
  if (left > 0) w_.sleep(left);
}
void Audio::closeOutput() { output_ = false; }

bool Audio::openInput() {
  w_.check();
  std::lock_guard hold(m);
  input_ = true, taken_ = 0, lost_ = 0;
  inputBegan_ = w_.us();
  const Aside own;
  inputOpened.push_back(inputBegan_);
  listening = true;
  return true;
}
size_t Audio::read(int16_t* samples, size_t count) {
  w_.check();
  if (!input_) return 0;
  const auto heard = [&] { return uint64_t(w_.us() - inputBegan_) * 16 / 1000; };
  if (failInputAfterUs >= 0 && w_.us() - inputBegan_ >= failInputAfterUs) return 0;
  // The board's buffer holds 128 ms; what is not fetched in time is gone.
  constexpr uint64_t kBuffer = 2048;
  if (heard() > taken_ + kBuffer) {
    const uint64_t gone = heard() - kBuffer - taken_;
    lost_ += uint32_t(gone), taken_ += gone;
  }
  if (heard() < taken_ + count) w_.sleep(int64_t((taken_ + count - heard()) * 1000 + 15) / 16);
  const uint64_t base = uint64_t(inputBegan_) * 16 / 1000;
  for (size_t i = 0; i < count; i++) samples[i] = source ? source(base + taken_ + i) : 0;
  taken_ += count;
  return count;
}

int16_t hum(uint64_t n) {
  if (n / 8000 % 4 == 3) return int16_t(n % 7) - 3;
  return int16_t(6000 * std::sin(double(n) * 2 * 3.14159265358979 * 220 / 16000) * (0.4 + 0.6 * std::sin(double(n) / 5200)));
}
int16_t silence(uint64_t n) { return int16_t(n % 3) - 1; }
int16_t counter(uint64_t n) { return int16_t(n % 30011) - 15000; }

// ---- Settings store ---------------------------------------------------------
bool Store::step() {
  writes++;
  if (cutAfter == 0) { if (cut) cut(); return false; }
  if (cutAfter > 0) cutAfter--;
  return true;
}
bool Store::get(const char* key, std::string& value) {
  std::lock_guard hold(m);
  const auto it = values.find(key);
  if (it == values.end()) return false;
  value = it->second;
  return true;
}
bool Store::set(const char* key, std::string_view value) {
  if (std::string_view(key).size() > 15) { std::fprintf(stderr, "simulator: the board's store allows 15 letters: %s\n", key); std::abort(); }
  if (!step()) return false;
  std::lock_guard hold(m);
  values[key] = std::string(value);
  return true;
}
bool Store::remove(const char* key) {
  if (!step()) return false;
  std::lock_guard hold(m);
  values.erase(key);
  return true;
}
bool Store::eraseAll() {
  if (!step()) return false;
  std::lock_guard hold(m);
  values.clear();
  return true;
}

// ---- Device -----------------------------------------------------------------
Device::Device(App app, bool real)
    : world(real), panel_(world), audio_(world), card_(world), wifi_(clock_, tasks_), net_(&world), bluetooth_(clock_), app_(std::move(app)) {
  audio_.source = hum;
}
Device::~Device() {
  world.kill();
  bluetooth_.silence();
  release();
}
void Device::release() {
  while (!kept_.empty()) kept_.pop_back();
  for (void* p : blocks_) std::free(p);
  blocks_.clear(), used_ = 0;
}

void Device::start(Wake why) {
  release();
  wake_ = why, starts++;
  bootedAt_ = world.us();
  panel_.boot(), audio_.boot(), buttons_.clear();
  sleepFor_ = -1, restarting_ = false, wakeAt_ = 0;
  state_ = State::Awake;
  for (bool lower : {false, true}) if (down_[lower]) buttons_.push({lower, true, 0});
  world.boot([this] { app_(*this); });
}
void Device::powerOn() {
  if (state_ != State::Off) return;
  state_ = State::Starting, startAt_ = world.us() + kStartMs * 1000, wake_ = Wake::PowerOn;
}
void Device::settle() {
  bluetooth_.silence();                            // before the application goes: the radio has a thread of its own
  release();
  buttons_.clear();
  wifi_.leave(), net_.hush();
  if (!lit.empty() && lit.back().on) lit.push_back({nowMs(), false});
  if (restarting_) {
    state_ = State::Starting, startAt_ = world.us() + kStartMs * 1000, wake_ = Wake::Restart;
  } else if (sleepFor_ >= 0) {
    state_ = State::Asleep;
    wakeAt_ = sleepFor_ ? world.us() + sleepFor_ * 1000000 : 0;
  } else {
    state_ = State::Off;
  }
}
void Device::run(int64_t ms) {
  const int64_t end = world.us() + ms * 1000;
  while (world.us() < end) {
    const int64_t left = end - world.us();
    switch (state_) {
      case State::Off: world.skip(left); break;
      case State::Starting: {
        const int64_t wait = startAt_ - world.us();
        if (wait > left) { world.skip(left); break; }
        if (wait > 0) world.skip(wait);
        start(wake_);
        break;
      }
      case State::Asleep: {
        const int64_t wait = wakeAt_ - world.us();
        if (!wakeAt_ || wait > left) { world.skip(left); break; }
        if (wait > 0) world.skip(wait);
        state_ = State::Starting, startAt_ = world.us() + kStartMs * 1000, wake_ = Wake::Timer;
        break;
      }
      case State::Awake:
        world.run(left);
        if (!world.alive()) settle();
        break;
    }
  }
}
bool Device::until(const std::function<bool()>& done, int64_t limitMs, int64_t stepMs) {
  const int64_t end = nowMs() + limitMs;
  while (!done()) {
    if (nowMs() >= end) return false;
    run(stepMs);
  }
  return true;
}
void Device::button(bool lower, bool down, bool bounce) {
  if (lower && lowerStuck) return;
  down_[lower] = down;
  if (state_ == State::Asleep) {
    if (lower && down) state_ = State::Starting, startAt_ = world.us() + kStartMs * 1000, wake_ = Wake::Button;
    return;
  }
  if (state_ != State::Awake) return;
  const int64_t t = clock_.ms();
  buttons_.push({lower, down, t});
  if (bounce) buttons_.push({lower, !down, t}), buttons_.push({lower, down, t + 1});
}
void Device::press(bool lower, int64_t holdMs) {
  button(lower, true);
  run(holdMs);
  button(lower, false);
}
void Device::pullPower() {
  world.kill();
  sleepFor_ = -1, restarting_ = false;
  settle();
}
void Device::restartNow() {
  world.kill();
  restarting_ = true;
  settle();
}

bool Device::Clock::utc(int64_t& seconds) {
  if (!d.utcSet_) return false;
  seconds = d.utcBase_ + (d.clockStands ? 0 : d.world.us() / 1000000);
  return true;
}
void Device::Tasks::start(const char* name, Priority p, size_t, std::function<void()> body) {
  d.world.start(name, p, std::move(body));
}
void Device::Light::set(bool on) {
  std::lock_guard hold(d.m_);
  const Aside own;
  if (d.lit.empty() ? on : d.lit.back().on != on) d.lit.push_back({d.nowMs(), on});
}
void Device::Power::sleep(int64_t seconds) {
  d.sleepFor_ = seconds;
  d.world.off();
}
void Device::Power::restart() {
  d.restarting_ = true;
  d.world.off();
}
MemoryState Device::memory() {
  const uint32_t left = uint32_t(memoryLimit - used_);
  return {{120000, 60000, 90000, 110000, 60000, 80000, left}};   // internal memory cannot be simulated; see docs/MEMORY.md
}
uint32_t Device::random() {
  std::lock_guard hold(m_);
  seed_ ^= seed_ << 13, seed_ ^= seed_ >> 17, seed_ ^= seed_ << 5;
  return seed_;
}
void* Device::allocate(size_t bytes) {
  std::lock_guard hold(m_);
  if (used_ + bytes > memoryLimit) return nullptr;
  used_ += bytes;
  blocks_.push_back(std::calloc(1, bytes));
  return blocks_.back();
}
void Device::log(std::string_view line) {
  std::lock_guard hold(m_);
  if (printLog) std::fprintf(stderr, "%8.3f %.*s\n", double(clock_.ms()) / 1000, int(line.size()), line.data());
  const Aside own;
  if (lines.size() < 20000) lines.emplace_back(line);
  if (onLine) onLine(line);
}

}  // namespace sim
