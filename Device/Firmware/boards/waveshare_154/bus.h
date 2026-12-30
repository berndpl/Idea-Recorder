// The only way the sequences in logic/ touch the board: pins, two buses, the sound clock and time.
// On the device idf/bus.cpp implements it, on the Mac a simulated board does, which checks every step.
#pragma once
#include <cstddef>
#include <cstdint>

namespace w154 {

class Bus {
 public:
  virtual ~Bus() = default;
  // Pins. level() only prepares the value; it appears on the pin while the pin is an output and not held.
  virtual void level(int pin, bool high) = 0;
  virtual void output(int pin) = 0;               // also takes the pin back from a peripheral
  virtual void input(int pin) = 0;                // high impedance
  virtual bool read(int pin) = 0;
  virtual void hold(int pin, bool on) = 0;        // freezes the pin, also through deep sleep and restarts
  // Time
  virtual void sleepMs(int ms) = 0;               // at least this long
  virtual int64_t nowMs() = 0;
  // Buses. False: no answer within a fixed time.
  virtual void spi(const uint8_t* data, size_t size) = 0;   // panel only; the panel never answers
  virtual bool i2cWrite(uint8_t address, const uint8_t* data, size_t size) = 0;
  virtual bool i2cRead(uint8_t address, uint8_t reg, uint8_t* data, size_t size) = 0;
  // Master, bit and word clock for this sample rate; 0 stops them. Silence is sent while nothing is written.
  virtual bool soundClock(int sampleRate) = 0;
};

}  // namespace w154
