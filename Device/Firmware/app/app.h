// The application's front door: a board calls run() once, on its first task.
#pragma once
#include <functional>
#include <string>
#include <string_view>

#include "platform/platform.h"

namespace app {

// Lines from a computer: USB on the device, a pseudo terminal in the simulator.
// The handler may be called from any task; it answers with zero or more lines.
class Console {
 public:
  virtual ~Console() = default;
  virtual void attach(std::function<std::string(std::string_view line)> handler) = 0;
};

struct Options {
  std::string name = "Ideas Recorder";   // the start of the name in Bluetooth and Bonjour
  int httpPort = 80;
  Console* console = nullptr;            // every command, development images only
  Console* cable = nullptr;              // only what Ideas may ask over the cable (cable.cpp); release images
  int longestSleep = 0;                  // seconds, 0: as long as the picture allows. Development: 120
  int64_t awakeAtLeast = 0;              // ms after each start. Development: 20 s for USB commands
};

[[noreturn]] void run(platform::Board& board, const Options& options);

}  // namespace app
