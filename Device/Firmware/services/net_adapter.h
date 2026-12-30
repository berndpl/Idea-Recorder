// Connects the network code in core/, which may not know the board, to the board and the note library.
#pragma once
#include "core/net/transport.h"
#include "platform/platform.h"
#include "services/library.h"

namespace services {

class BoardTransport : public net::Transport {
 public:
  explicit BoardTransport(platform::Board& b) : b_(b) {}
  std::unique_ptr<net::Connection> connect(const std::string& host, int port, bool encrypted, int64_t limitMs) override;
  int64_t ms() override { return b_.clock().ms(); }
 private:
  platform::Board& b_;
};

// Remembers its place, so reading in order needs no extra seek on the card.
class ReaderSource : public net::Source {
 public:
  explicit ReaderSource(Reader& r) : r_(r) {}
  uint32_t size() const override { return r_.size(); }
  int read(uint32_t offset, void* data, size_t size) override;
 private:
  Reader& r_;
  uint32_t at_ = UINT32_MAX;
};

}  // namespace services
