#include "firmware/variant.h"
#include "platform/start.h"

namespace variant {
namespace {
class Cable final : public app::Console {
 public:
  void attach(std::function<std::string(std::string_view)> handler) override { platform::startCable(std::move(handler)); }
};
}  // namespace

void begin() {}
[[noreturn]] void start(platform::Board& board) {
  static Cable cable;
  app::Options o;
  o.cable = &cable;
  app::run(board, o);
}
}  // namespace variant
