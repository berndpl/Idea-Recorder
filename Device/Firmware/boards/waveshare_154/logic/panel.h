// The e-paper controller (SSD1681) with its built-in waveform. HARDWARE-FACTS 8.
#pragma once
#include "boards/waveshare_154/bus.h"

namespace w154 {

class PanelDriver {
 public:
  explicit PanelDriver(Bus& bus) : bus_(bus) {}

  bool begin();                                    // wakes the controller; false: it does not answer
  // Blocks until the picture is on the glass, at most 5 s. After one failure the panel is given up until the next
  // start (REQ-EPD-6). A partial refresh becomes a full one while the old picture is unknown.
  bool show(const uint8_t* bits, bool full);
  void sleep();                                    // memory kept, about 2 uA
  bool dead() const { return state_ == State::Dead; }

 private:
  enum class State : uint8_t { Asleep, Ready, Dead };
  void command(uint8_t c, const uint8_t* data = nullptr, size_t size = 0);
  void picture(uint8_t bank, const uint8_t* bits);
  bool ready(int64_t until);
  bool wake();
  bool refresh(uint8_t how, int64_t until);
  bool giveUp();
  Bus& bus_;
  State state_ = State::Asleep;
  bool known_ = false;                             // its memory holds the picture on the glass
};

}  // namespace w154
