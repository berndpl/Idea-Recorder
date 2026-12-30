// A board with nothing on it: the smallest complete implementation of platform.h. Copy it to begin a new board
// (docs/PORTING.md) and replace one part after the other. The application runs on it and says what is missing.
#pragma once
#include "platform/platform.h"

namespace stub {

platform::Board& board();

// Thrown by sleep() and restart(), which on a real board do not return.
struct PowerOff {};

}  // namespace stub
