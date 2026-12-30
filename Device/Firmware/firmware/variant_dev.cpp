#include "app/dev_board.h"
#include "app/selftest.h"
#include "firmware/variant.h"
#include "platform/start.h"
#include "sdkconfig.h"

namespace variant {
namespace {
class UsbConsole final : public app::Console {
 public:
  void attach(std::function<std::string(std::string_view)> handler) override { platform::setConsoleHandler(std::move(handler)); }
};
}  // namespace

void begin() { platform::startConsole(); }

[[noreturn]] void start(platform::Board& board) {
  static UsbConsole console;
#ifdef CONFIG_RECORDER_SELFTEST
  selftest::run(board, &console);
#else
  app::Options o;
  const platform::Development rules = platform::development();
  o.name = rules.name;
  static app::DevBoard dev(board, console);
  o.console = &dev.console();
  o.longestSleep = rules.longestSleepSeconds;
  o.awakeAtLeast = rules.awakeMs;
  app::run(dev, o);
#endif
}
}  // namespace variant
