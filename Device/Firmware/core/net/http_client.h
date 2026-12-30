// A small HTTP/1.1 client. One request per connection; everything it waits for or stores has a limit.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/net/transport.h"

namespace net {

enum class Fault : uint8_t {
  None,
  Connect,     // no connection, also a refused certificate
  Timeout,
  Cut,         // the connection ended too early
  Cancelled,
  TooBig,      // the reply is larger than allowed
  Broken,      // not HTTP
  Redirect,    // sent elsewhere, and the request does not allow that
  Source,      // the bytes to send could not be read
};

struct Request {
  std::string method = "GET", host, target = "/";
  int port = 443;
  bool encrypted = true;
  std::vector<std::pair<std::string, std::string>> headers;
  Source* body = nullptr;
  size_t maxReply = 64 * 1024;
  // The whole upload, then the whole reply, must end within these, however slowly bytes trickle.
  int64_t sendMs = 90'000, replyMs = 60'000;
  // Never for a request with a key: a redirect would carry it to another server.
  int redirects = 0;
};
struct Reply {
  int status = 0;
  std::vector<std::pair<std::string, std::string>> headers;  // names in lower case
  std::string_view header(std::string_view name) const;      // empty if absent
};

class Client {
 public:
  // A connection attempt cannot be ended from outside, so this limit keeps a cancel below 5 s.
  static constexpr int64_t kConnectMs = 4'000, kWriteMs = 4'000, kSliceMs = 500, kTellableMs = 100;
  static constexpr size_t kHeaderBytes = 8 * 1024, kMinBuffer = 1024;

  // `buffer` is the only transfer memory and must outlive the client. `cancelled` is asked at least every 4 s.
  Client(Transport& t, uint8_t* buffer, size_t size, std::function<bool()> cancelled)
      : t_(t), buffer_(buffer), size_(size), cancelled_(std::move(cancelled)) {}

  // The whole exchange. With a Fault, `body` is empty; `reply.status` tells how far it came.
  Fault fetch(const Request& r, Reply& reply, std::string& body);

  // For streams: after open() returned None, read() gives body bytes until an error, or 0 at the end.
  Fault open(const Request& r, Reply& reply);
  // `got` 0 with None means: nothing within limitMs, or the end if ended().
  Fault read(void* data, size_t size, int64_t limitMs, size_t& got);
  bool ended() const { return ended_; }
  void close() { c_.reset(); }

 private:
  enum class Framing : uint8_t { Sized, Chunked, UntilClose };
  Fault send(const Request& r);
  Fault fill(int64_t until);                       // more bytes into the buffer
  Fault line(std::string& out, int64_t until);
  Fault head(Reply& reply, int64_t until);
  Fault body(void* data, size_t size, int64_t until, size_t& got);

  Transport& t_;
  uint8_t* buffer_;
  size_t size_;
  std::function<bool()> cancelled_;
  std::unique_ptr<Connection> c_;
  size_t from_ = 0, to_ = 0, headerBytes_ = 0;
  Framing framing_ = Framing::Sized;
  uint64_t left_ = 0;
  bool ended_ = false, firstChunk_ = true;
};

struct Url { std::string host, target = "/"; int port = 80; bool encrypted = false; };
bool parseUrl(std::string_view text, Url& out);
std::string lower(std::string_view s);

}  // namespace net
