// The self-test of docs/DEPLOY.md, an image of its own: tries each part of a board once and reports PASS or FAIL. It
// writes nothing to the card and keeps no setting. Same code in the simulator (recorder_sim --selftest).
#pragma once
#include "app/app.h"

namespace selftest {

// Lines for the computer:  [Test] <part> PASS|FAIL <words>   and at the end, repeated until the board is switched off,
// [Test] DONE pass=<n> fail=<n> card=empty|files|none
// The computer may send "TIME <seconds since 1970>"; a board whose clock was never set needs it.
[[noreturn]] void run(platform::Board& board, app::Console* console);

}  // namespace selftest
