// Commands over USB. Only in development images: firmware/CMakeLists.txt leaves this file out of a release.
#include "platform/start.h"

#include "boards/waveshare_154/idf/parts.h"
#include "boards/waveshare_154/logic/identity.h"
#include "boards/waveshare_154/logic/start.h"

namespace w154 {
namespace {
std::function<std::string(std::string_view)> g_handler;
std::unique_ptr<platform::Signal> g_ready;

constexpr size_t kOutput = 16384;                 // room for a picture of 10,007 bytes and the lines around it; external memory

void serve() {
  g_ready->wait(-1);                              // meanwhile the driver's buffer keeps what arrives
  serveUsb([](std::string_view line) {
    // The board's own command: the start is long over when a computer connects.
    return line == "START?" ? startReport() : line == "STACKS?" ? stackReport() : g_handler(line);
  });
}

void beginConsole() {
  if (!beginUsb(kOutput)) return;
  g_ready = tasks().signal();
  // Low: making and sending a picture takes a while, and must not hold up the presses that are being measured (seen on a real board).
  tasks().start("console", platform::Priority::Low, 6144, serve);
}
void setHandler(std::function<std::string(std::string_view)> handler) {
  g_handler = std::move(handler);
  if (g_ready) g_ready->set();
}
}  // namespace
}  // namespace w154

namespace platform {
void startConsole() { w154::beginConsole(); }
void setConsoleHandler(std::function<std::string(std::string_view)> handler) { w154::setHandler(std::move(handler)); }
Development development() { return {w154::identity().name, int(w154::kDevSleepSeconds), w154::kDevAwakeMs}; }
}  // namespace platform
