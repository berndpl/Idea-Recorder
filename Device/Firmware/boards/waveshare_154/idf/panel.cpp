#include "boards/waveshare_154/logic/panel.h"

#include <optional>

#include "boards/waveshare_154/idf/parts.h"

namespace w154 {
namespace {
std::optional<PanelDriver> g_driver;

class EPaper final : public platform::Panel {
 public:
  bool show(const gfx::Canvas& turned, platform::Refresh kind) override {
    platform::Lock l(*lock_);
    const bool was = g_driver->dead();
    const bool ok = g_driver->show(turned.data(), kind == platform::Refresh::Full);
    if (!ok && !was) log("[Screen] does not answer, given up until the next start");
    return ok;
  }
  void sleep() override {
    platform::Lock l(*lock_);
    g_driver->sleep();
  }

 private:
  std::unique_ptr<platform::Mutex> lock_ = tasks().mutex();      // sleeping must wait for a running refresh
};
}  // namespace

platform::Panel& panel() {
  static EPaper p;
  return p;
}
bool beginPanel() {
  g_driver.emplace(bus());
  return g_driver->begin();
}

}  // namespace w154
