// Codec (ES8311) and amplifier (NS4150B): registers, and the order in which clocks, codec and amplifier go on and off.
// HARDWARE-FACTS 9. Not safe for several tasks; the caller holds a lock.
#pragma once
#include "boards/waveshare_154/bus.h"

namespace w154 {

class SoundDriver {
 public:
  explicit SoundDriver(Bus& bus) : bus_(bus) {}

  bool present();                        // the codec answers with its own identity
  // Refused during a capture at another rate, because both directions share one clock. Does not wait itself, so that
  // a capture never waits for a sound: the caller lets waitMs pass without the lock, then sound is heard whole.
  bool openOutput(int rate, int& waitMs);
  void closeOutput() { playing_ = false; }   // the amplifier stays on for the next sound until rest()
  // A capture always wins: a sound at another rate ends.
  bool openInput();
  void closeInput() { capturing_ = false; }
  void rest();                           // amplifier off if nothing plays; never blocks
  void off();                            // before deep sleep

  bool playing() const { return playing_; }
  bool capturing() const { return capturing_; }
  int rate() const { return rate_; }

 private:
  bool write(uint8_t reg, uint8_t value);
  bool start(int rate);
  void amplifier(bool on);
  Bus& bus_;
  int rate_ = 0;                         // 0: clocks and codec are off
  int64_t awakeAt_ = 0;                  // when the amplifier passes everything on
  bool amplifier_ = false, playing_ = false, capturing_ = false;
};

}  // namespace w154
