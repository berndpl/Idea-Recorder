// S7: a further board needs its own folder and nothing else. The application is compiled and linked unchanged.
#include <atomic>
#include <memory>
#include <thread>

#include "app/app.h"
#include "boards/stub/board.h"
#include "tests/check.h"

namespace {
struct Port final : app::Console {
  void attach(std::function<std::string(std::string_view)>) override { attached = true; }
  std::atomic<bool> attached{false};
};
}  // namespace

TEST(S7_new_board_runs_the_application_without_changes_elsewhere) {
  static Port port;                                  // outlives this test: the application never ends
  static app::Options options;
  options.console = &port;
  std::thread([] { app::run(stub::board(), options); }).detach();
  for (int i = 0; i < 500 && !port.attached; i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
  CHECK(port.attached);
}
