// What an image needs from its board before the application runs. Each board folder defines these, so firmware/ names no
// board: adding one changes the build's list of folders and nothing else (docs/PORTING.md).
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

#include "platform/platform.h"

namespace platform {

// Starts every part, reports the silent ones as "[Start] ..." and goes on without them.
// Does not return after repeated crashes: then only the minimal state runs.
Board& startBoard();

// Release images: lines from the USB port go to the handler, and its answers back. What may be asked: app/cable.cpp.
void startCable(std::function<std::string(std::string_view line)> handler);

// Only in development images; a release has no such code (S1-09).
// Reads lines from the USB port and prints the answer of the handler; lines wait until one is given. START? is
// answered here: how long each part took to start, and which are silent. The USB pins are never touched as ordinary
// pins (R-DEV-1).
void startConsole();
void setConsoleHandler(std::function<std::string(std::string_view line)> handler);
struct Development {
  const char* name;                                  // not found by the Ideas app (R-DEV-3)
  int longestSleepSeconds;                           // USB is gone while the board sleeps
  int64_t awakeMs;                                   // for commands after every start
};
Development development();

}  // namespace platform
