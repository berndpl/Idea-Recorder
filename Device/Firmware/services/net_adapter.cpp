#include "services/net_adapter.h"

namespace services {
namespace {
class BoardConnection : public net::Connection {
 public:
  explicit BoardConnection(std::unique_ptr<platform::Stream> s) : s_(std::move(s)) {}
  ~BoardConnection() override { s_->close(); }
  int read(void* data, size_t size, int64_t limitMs) override { return s_->read(data, size, limitMs); }
  bool write(const void* data, size_t size, int64_t limitMs) override { return s_->write(data, size, limitMs); }
 private:
  std::unique_ptr<platform::Stream> s_;
};
}  // namespace

std::unique_ptr<net::Connection> BoardTransport::connect(const std::string& host, int port, bool encrypted, int64_t limitMs) {
  auto s = b_.net().connect(host, port, encrypted, limitMs);
  return s ? std::make_unique<BoardConnection>(std::move(s)) : nullptr;
}

int ReaderSource::read(uint32_t offset, void* data, size_t size) {
  if (offset != at_ && !r_.seek(offset)) return at_ = UINT32_MAX, -1;
  const int n = r_.read(data, size);
  at_ = n >= 0 ? offset + uint32_t(n) : UINT32_MAX;
  return n;
}

}  // namespace services
