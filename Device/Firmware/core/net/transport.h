// What network code in core/ needs from outside: a connection, the time, and bytes to send.
// services/net_adapter.h connects these to the board and the note library; core/ may include neither.
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace net {

class Connection {
 public:
  virtual ~Connection() = default;
  virtual int read(void* data, size_t size, int64_t limitMs) = 0;  // bytes, 0 at a clean end, -1 on an error or at the limit
  virtual bool write(const void* data, size_t size, int64_t limitMs) = 0;
};
class Transport {
 public:
  virtual ~Transport() = default;
  virtual std::unique_ptr<Connection> connect(const std::string& host, int port, bool encrypted, int64_t limitMs) = 0;
  virtual int64_t ms() = 0;
};
// Bytes of a known number that can be read from any position, so that nothing large is held in memory.
class Source {
 public:
  virtual ~Source() = default;
  virtual uint32_t size() const = 0;
  virtual int read(uint32_t offset, void* data, size_t size) = 0;  // bytes, 0 at the end, -1 on an error
};
class TextSource : public Source {
 public:
  explicit TextSource(std::string text) : text_(std::move(text)) {}
  uint32_t size() const override { return uint32_t(text_.size()); }
  int read(uint32_t offset, void* data, size_t size) override;
 private:
  std::string text_;
};

}  // namespace net
