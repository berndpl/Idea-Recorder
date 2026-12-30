// A window that shows the glass and has the two buttons. Mac only, no outside library.
#pragma once
#include <functional>

#include "core/gfx/canvas.h"

namespace window {

struct Hooks {
  std::function<gfx::Canvas()> glass;                // as the panel sees it
  std::function<int()> turn;                         // 0 portrait, 1 landscape, 2 down: turns the drawn device
  std::function<bool()> light;
  std::function<void(bool lower, bool down)> button;
  std::function<void()> closed;
};
void run(const Hooks& hooks);                        // on the main thread, until the window is closed

}  // namespace window
