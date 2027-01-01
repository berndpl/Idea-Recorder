#include "boards/waveshare_154/idf/parts.h"
#include "firmware/variant.h"
#include "platform/start.h"

namespace {
constexpr size_t kAppStack = 12 * 1024;           // screens are laid out on it; docs/MEMORY.md
}

extern "C" void app_main() {
  if (!w154::diskModeRequested()) variant::begin();
  platform::Board& board = platform::startBoard();
  // Its own task, because this one is pinned to the core of the radios and has a small stack that is then given back.
  board.tasks().start("app", platform::Priority::Normal, kAppStack, [&board] {
    w154::runRequestedDiskMode(board);
    variant::start(board);
  });
}
