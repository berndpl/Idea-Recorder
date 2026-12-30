// A model of the reference board at the level of pins and buses, written from docs/HARDWARE-FACTS.md and not from the
// drivers. It behaves like the parts (state, busy times, wrong answers) and writes down every step that would damage
// the board, lose power or confuse a part. A test ends with `CHECK_EQ(board.faults(), "")`.
#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "boards/waveshare_154/bus.h"

namespace model {

enum class Mood { Normal, Silent, WrongIdentity };

class Board final : public w154::Bus {
 public:
  // ---- Settings of a test
  bool usb = false, lowerPressed = false, upperPressed = false;
  Mood codec = Mood::Normal, clockChip = Mood::Normal;
  bool panelMissing = false;                 // BUSY stays low whatever happens
  int64_t panelStuckFrom = -1;               // BUSY stays high from this time on
  int codecDiesAfter = -1;                   // writes until the codec stops answering
  int clockWritesLeft = -1;

  // ---- What happened
  std::vector<std::pair<uint8_t, std::vector<uint8_t>>> panelLog;   // command, data (pictures shortened to 1 byte)
  std::vector<std::pair<int, int>> codecLog;                        // register, value
  std::vector<std::pair<int64_t, bool>> amplifierLog;
  std::vector<int64_t> refreshes;
  std::array<uint8_t, 5000> glass{};
  std::array<uint8_t, 18> clockRegisters{};
  std::array<uint8_t, 256> codecRegisters{};
  int soundRate = 0;
  int64_t longestStep = 0;

  Board() {
    glass.fill(0x55);
    clockRegisters[4] = 0x80;                // first power: the oscillator flag is set (11)
  }
  std::string faults() const {
    std::string all;
    for (const auto& f : faults_) all += f + "; ";
    return all;
  }
  int64_t now() const { return now_; }
  bool high(int pin) const { return pad(pin); }
  bool held(int pin) const { return pins_[pin].held; }
  bool poweredByHold() const { return pad(17); }
  bool alive() const { return alive_; }
  // From now on the board must stay on by itself: every later step checks GPIO17.
  void mustStayOn() { watched_ = true; check(); }
  // Restart, crash, watchdog, waking: registers are lost, held pins are not (17.1, 17.3).
  void coreReset() {
    for (Pin& p : pins_) {
      p.level = p.out = p.chosen = false;
      if (!p.held) p.shownOut = p.shownLevel = false;
    }
    soundRate = 0;
    railsChanged();
    check();
  }

  // ---- Bus
  void level(int pin, bool high) override {
    allowed(pin);
    pins_[pin].level = high, pins_[pin].chosen = true;
    changed(pin);
  }
  void output(int pin) override {
    allowed(pin);
    if (!pins_[pin].chosen) fault("output before its level");      // 5.1, point 6
    pins_[pin].out = true;
    changed(pin);
  }
  void input(int pin) override {
    allowed(pin);
    pins_[pin].out = false;
    changed(pin);
  }
  bool read(int pin) override {
    if (pin == 8) return panelBusy() && (panelAsleep_ || panelStuckFrom >= 0 || now_ >= panelBusyFrom_);
    return pad(pin);
  }
  void hold(int pin, bool on) override {
    allowed(pin);
    if (pin > 21) fault("hold above GPIO21 needs the global hold as well");
    pins_[pin].held = on;
    changed(pin);
  }
  void sleepMs(int ms) override {
    now_ += ms;
    longestStep = std::max<int64_t>(longestStep, ms);
    panelProgress();
  }
  int64_t nowMs() override { return now_; }

  void spi(const uint8_t* data, size_t size) override {
    if (pad(6)) return fault("panel bus used without supply");
    if (now_ - panelRailSince_ < 10) fault("panel used less than 10 ms after its supply came");
    if (pad(11)) return fault("panel bus used without select");
    if (!driven(12) || !driven(13)) fault("panel clock or data pin is no output");
    now_ += int64_t(size) / 1250;            // 10 MHz
    if (!pad(10)) {
      if (size != 1) return fault("a command is one byte");
      panelCommand(data[0]);
    } else {
      panelData(data, size);
    }
  }
  bool i2cWrite(uint8_t address, const uint8_t* data, size_t size) override {
    if (!i2cReady()) return false;
    if (address == 0x18) return codecWrite(data, size);
    if (address == 0x51) return clockWrite(data, size);
    fault("unknown address");
    return false;
  }
  bool i2cRead(uint8_t address, uint8_t reg, uint8_t* out, size_t size) override {
    if (!i2cReady()) return false;
    if (address == 0x18) {
      if (codec == Mood::Silent) return false;
      for (size_t i = 0; i < size; i++) out[i] = codecRegisters[reg];   // stays at one register, as on a real board
      if (codec == Mood::WrongIdentity && reg >= 0xFD) std::memset(out, 0x42, size);
      return true;
    }
    if (address == 0x51 && clockChip != Mood::Silent && reg + size <= clockRegisters.size()) {
      std::memcpy(out, &clockRegisters[reg], size);
      if (clockChip == Mood::WrongIdentity) std::memset(out, 0xFF, size);
      return true;
    }
    return false;
  }
  bool soundClock(int rate) override {
    if (rate && pad(42)) fault("sound clock without codec supply");
    if (!rate && pad(46)) fault("sound clock stopped while the amplifier is on");
    soundRate = rate;
    return true;
  }

 private:
  struct Pin { bool level = false, out = false, held = false, shownLevel = false, shownOut = false, chosen = false; };

  void fault(const char* what) {
    for (const auto& f : faults_) if (f == what) return;
    faults_.push_back(what);
  }
  void allowed(int pin) {
    if (pin == 19 || pin == 20) fault("USB pin touched");
    if (pin >= 33 && pin <= 37) fault("memory pin touched");
  }
  bool driven(int pin) const { return pins_[pin].shownOut; }
  bool pad(int pin) const {
    const Pin& p = pins_[pin];
    if (pin == 18) return !lowerPressed;
    if (pin == 0) return !upperPressed;
    if (p.shownOut) return p.shownLevel;
    // Resistors on the board (4): rails off, hold off, amplifier off by default.
    return pin == 6 || pin == 42 || pin == 47 || pin == 48 || pin == 3 || (pin >= 39 && pin <= 41);
  }
  void changed(int pin) {
    Pin& p = pins_[pin];
    if (!p.held) {
      const bool was = pad(pin);
      p.shownLevel = p.level;
      p.shownOut = p.out;
      if (pad(pin) != was) edge(pin, pad(pin));
    }
    check();
  }
  void edge(int pin, bool high) {
    if (pin == 6 || pin == 42) railsChanged();
    if (pin == 9) panelReset(high);
    if (pin == 46) {
      amplifierLog.push_back({now_, high});
      if (high && !soundRate) fault("amplifier on without a running codec clock");
    }
  }
  void railsChanged() {
    const bool panelOn = !pad(6), soundOn = !pad(42);
    if (panelOn && !panelOn_) {
      panelRailSince_ = now_;
      panelReady_ = panelAsleep_ = false;
    }
    if (!panelOn && panelOn_) {
      if (panelBusyUntil_ > now_) fault("panel supply cut during a refresh");
      bank_[0].fill(0xA5), bank_[1].fill(0x5A);       // memory is lost
      panelReady_ = panelAsleep_ = false;
    }
    if (soundOn && !soundOn_) {
      soundRailSince_ = now_;
      codecFirst_ = true;
      codecRegisters.fill(0);
      codecRegisters[0x06] = 0x23, codecRegisters[0xFD] = 0x83, codecRegisters[0xFE] = 0x11;
    }
    panelOn_ = panelOn, soundOn_ = soundOn;
  }
  void check() {
    if (watched_ && !pad(17)) fault("GPIO17 is low");
    if (watched_ && !pad(17) && !usb && !lowerPressed) alive_ = false;
    for (int p = 9; p <= 13; p++) if (pad(6) && driven(p) && pad(p)) fault("panel fed through its signal pins");
    for (int p : {14, 15, 38, 45}) if (pad(42) && driven(p) && pad(p)) fault("codec fed through its signal pins");
  }
  bool i2cReady() {
    if (pad(42)) fault("I2C without the sound rail");
    else if (now_ - soundRailSince_ < 5) fault("I2C less than 5 ms after the sound rail came");
    else return true;
    return false;
  }

  // ---- Panel (8)
  bool panelBusy() const {
    if (panelMissing || pad(6)) return false;
    if (panelStuckFrom >= 0 && now_ >= panelStuckFrom) return true;
    return panelAsleep_ || panelBusyUntil_ > now_;
  }
  void panelReset(bool high) {
    if (pad(6)) return;
    if (!high) {
      resetSince_ = now_;
    } else if (resetSince_ >= 0) {
      if (now_ - resetSince_ < 10) return fault("panel reset shorter than 10 ms");
      panelAsleep_ = false, panelReady_ = true;
      registers_ = {};
      panelQuietUntil_ = now_ + 10;
      panelBusyFrom_ = now_ + 1, panelBusyUntil_ = now_ + 2;
    }
  }
  void panelCommand(uint8_t c) {
    panelProgress();
    if (panelMissing) return;
    if (panelAsleep_ || !panelReady_) return fault("panel command without a reset before");
    if (panelBusy()) return fault("panel command while busy");
    if (now_ < panelQuietUntil_) fault("panel command less than 10 ms after a reset");
    command_ = c;
    panelLog.push_back({c, {}});
    if (c == 0x12) {
      registers_ = {};
      panelBusyFrom_ = now_ + 1, panelBusyUntil_ = now_ + 2;
      panelQuietUntil_ = now_ + 10;
    }
    if (c == 0x20) start();
  }
  void panelData(const uint8_t* d, size_t size) {
    if (panelMissing) return;
    if (panelAsleep_ || panelBusy()) return fault("panel data while busy");
    const bool picture = command_ == 0x24 || command_ == 0x26;
    auto& log = panelLog.back().second;
    if (picture) {
      if (registers_[0x4E] != std::vector<uint8_t>{0} || registers_[0x4F] != std::vector<uint8_t>{0, 0} || size != 5000)
        fault("picture does not start at the origin or has a wrong size");
      std::memcpy(bank_[command_ == 0x26].data(), d, std::min<size_t>(size, 5000));
      log.push_back(d[0]);
      registers_[0x4E] = registers_[0x4F] = {0xFF};    // counters have moved on
    } else {
      log.insert(log.end(), d, d + size);
      registers_[command_] = log;
      if (command_ == 0x10 && size == 1 && d[0] == 1) panelAsleep_ = true;
    }
  }
  void start() {
    using Bytes = std::vector<uint8_t>;
    if (registers_[0x01] != Bytes{0xC7, 0, 0} || registers_[0x11] != Bytes{3} || registers_[0x44] != Bytes{0, 0x18} ||
        registers_[0x45] != Bytes{0, 0, 0xC7, 0} || registers_[0x3C] != Bytes{5} || registers_[0x18] != Bytes{0x80})
      fault("refresh without the full set-up");
    const Bytes& how = registers_[0x22];
    if (how == Bytes{0xF7}) {
      next_ = bank_[0];
      panelBusyFrom_ = now_ + 1, panelBusyUntil_ = now_ + 2510;
    } else if (how == Bytes{0xFF}) {
      // Only pixels that differ between the banks move; a wrong old bank leaves old pictures on the glass.
      next_ = glass;
      for (size_t i = 0; i < next_.size(); i++) {
        const uint8_t moves = bank_[0][i] ^ bank_[1][i];
        next_[i] = uint8_t((next_[i] & ~moves) | (bank_[0][i] & moves));
      }
      panelBusyFrom_ = now_ + 1, panelBusyUntil_ = now_ + 460;
    } else {
      return fault("unknown refresh");
    }
    pending_ = true;
    refreshes.push_back(now_);
  }
  void panelProgress() {
    if (pending_ && now_ >= panelBusyUntil_) glass = next_, pending_ = false;
  }

  // ---- Codec (9)
  bool codecWrite(const uint8_t* d, size_t size) {
    if (codec == Mood::Silent || size != 2) return false;
    if (std::exchange(codecFirst_, false)) return false;       // the first write after power-up may fail
    if (codecDiesAfter == 0) return false;
    if (codecDiesAfter > 0) codecDiesAfter--;
    codecLog.push_back({d[0], d[1]});
    if (!soundRate && d[0] != 0x44) fault("codec register written without its master clock");
    codecRegisters[d[0]] = d[1];
    return true;
  }
  // ---- Clock (11)
  bool clockWrite(const uint8_t* d, size_t size) {
    if (clockChip == Mood::Silent || clockWritesLeft == 0) return false;
    if (clockWritesLeft > 0) clockWritesLeft--;
    if (d[0] == 0 && size == 2 && !(d[1] & 0x20) && !(clockRegisters[0] & 0x20)) fault("clock started twice");
    for (size_t i = 1; i < size; i++) {
      const size_t reg = d[0] + i - 1;
      if (reg >= 4 && reg <= 10 && !(clockRegisters[0] & 0x20)) fault("time written while the clock runs");
      clockRegisters[reg] = d[i];
    }
    return true;
  }

  std::array<Pin, 49> pins_{};
  std::vector<std::string> faults_;
  int64_t now_ = 0, panelRailSince_ = 0, soundRailSince_ = 0;
  bool watched_ = false, alive_ = true, panelOn_ = false, soundOn_ = false, codecFirst_ = true;
  bool panelReady_ = false, panelAsleep_ = false, pending_ = false;
  int64_t panelBusyFrom_ = 0,                  // the line rises a moment after the command (8.2)
          panelBusyUntil_ = 0, panelQuietUntil_ = 0, resetSince_ = -1;
  uint8_t command_ = 0;
  std::array<std::vector<uint8_t>, 256> registers_;
  std::array<uint8_t, 5000> bank_[2]{}, next_{};
};

}  // namespace model
