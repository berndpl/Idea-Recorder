// The small part of HTTP/1.1 the Ideas app uses (spec 5.3): read one bounded request, refuse browsers, name replies.
#pragma once
#include "core/model/screenshot_name.h"
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace http {

constexpr size_t kMaxTarget = 1024, kMaxHead = 6 * 1024 /* with its empty line */, kMaxBody = 2 * 1024;
using Fields = std::vector<std::pair<std::string, std::string>>;
const std::string* find(const Fields& fields, std::string_view name);

struct Request {
  std::string method, path;
  Fields query, headers;             // header names in lower case
  std::string body;
};

// Takes bytes as they arrive. Bad has a status to answer with.
class Reader {
 public:
  enum class State : uint8_t { More, Done, Bad };
  State feed(std::string_view bytes);
  int status() const { return status_; }
  const Request& request() const { return request_; }
  bool started() const { return !head_.empty() || inBody_; }

 private:
  State bad(int status) { status_ = status; return state_ = State::Bad; }
  State readHead();
  std::string head_;
  Request request_;
  size_t length_ = 0;
  bool inBody_ = false;
  int status_ = 0;
  State state_ = State::More;
};

std::optional<std::string> decode(std::string_view text, bool plusIsSpace);
std::optional<Fields> parseForm(std::string_view text);   // also a query string; refuses a doubled name
std::optional<uint32_t> number(const std::string* text);  // digits only

// True if a browser sent it for some website, or if the Host is a name that a website could own (rebinding).
// The device serves no page, so no browser request can be its own. The app sends none of these headers and
// addresses the device by IPv4 address or .local name.
bool foreign(const Request& r);
bool ownAddress(std::string_view host);

const char* reason(int status);
std::string head(int status, std::string_view type, uint64_t length, std::string_view extra = {});  // extra ends in CRLF
using model::validScreenshotName;

}  // namespace http
