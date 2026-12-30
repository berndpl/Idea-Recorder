#include "core/sync/http.h"

#include <charconv>

namespace http {

namespace {
bool digit(char c) { return c >= '0' && c <= '9'; }
char lower(char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; }
std::string lower(std::string_view s) { std::string o(s); for (char& c : o) c = lower(c); return o; }
bool token(std::string_view s) {
  for (char c : s) if (c <= ' ' || c >= 127 || std::string_view("()<>@,;:\\\"/[]?={}").find(c) != std::string_view::npos) return false;
  return !s.empty();
}
std::string_view trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
  return s;
}
int hex(char c) {
  c = lower(c);
  return digit(c) ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}
}  // namespace

const std::string* find(const Fields& fields, std::string_view name) {
  for (const auto& [n, v] : fields) if (n == name) return &v;
  return nullptr;
}

Reader::State Reader::feed(std::string_view bytes) {
  if (state_ != State::More) return state_;
  if (!inBody_) {
    const size_t before = head_.size();
    head_.append(bytes.substr(0, kMaxHead - before));
    const size_t from = before > 3 ? before - 3 : 0;
    const size_t end = head_.find("\r\n\r\n", from);
    if (end == std::string::npos) return head_.size() == kMaxHead ? bad(431) : State::More;
    const size_t used = end + 4 - before;
    head_.resize(end + 2);
    inBody_ = true;
    if (readHead() == State::Bad) return state_;
    bytes.remove_prefix(used);
  }
  // Bytes after the announced body would be a second request. Each connection carries one, so they are dropped.
  request_.body.append(bytes.substr(0, length_ - request_.body.size()));
  return state_ = request_.body.size() == length_ ? State::Done : State::More;
}

Reader::State Reader::readHead() {
  std::string_view in = head_;
  const auto line = [&] {
    const size_t end = in.find("\r\n");
    const std::string_view l = in.substr(0, end);
    in.remove_prefix(end + 2);
    return l;
  };
  for (char c : head_) if (c == '\0') return bad(400);
  const std::string_view first = line();
  const size_t a = first.find(' '), b = first.rfind(' ');
  if (a == std::string_view::npos || a == b) return bad(first.size() > kMaxTarget ? 414 : 400);
  const std::string_view target = first.substr(a + 1, b - a - 1), version = first.substr(b + 1);
  if (!token(first.substr(0, a))) return bad(400);
  if (version != "HTTP/1.1" && version != "HTTP/1.0") return bad(version.starts_with("HTTP/") ? 505 : 400);
  if (target.size() > kMaxTarget) return bad(414);
  if (target.empty() || target[0] != '/') return bad(400);
  for (char c : target) if (c <= ' ' || c >= 127) return bad(400);
  const size_t mark = target.find('?');
  request_.method = first.substr(0, a);
  request_.path = target.substr(0, mark);
  bool counted = false;
  while (!in.empty()) {
    const std::string_view l = line();
    const size_t colon = l.find(':');
    if (colon == std::string_view::npos || !token(l.substr(0, colon)) || request_.headers.size() == 64) return bad(400);
    const std::string name = lower(l.substr(0, colon));
    const std::string_view value = trim(l.substr(colon + 1));
    if (value.find_first_of("\r\n") != std::string_view::npos) return bad(400);
    if (name == "transfer-encoding") return bad(501);     // the app announces lengths
    if (name == "host" && find(request_.headers, name)) return bad(400);
    if (name == "content-length") {
      const std::string text(value);
      const auto n = number(&text);
      if (counted || !n) return bad(400);
      counted = true, length_ = *n;
    }
    request_.headers.emplace_back(name, value);
  }
  if (!find(request_.headers, "host")) return bad(400);
  if (mark != std::string_view::npos) {
    auto q = parseForm(target.substr(mark + 1));
    if (!q) return bad(400);
    request_.query = std::move(*q);
  }
  if (length_ > kMaxBody) return bad(413);
  return State::More;
}

std::optional<std::string> decode(std::string_view s, bool plus) {
  std::string out;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '%') {
      const int high = i + 2 < s.size() ? hex(s[i + 1]) : -1, low = high < 0 ? -1 : hex(s[i + 2]);
      if (low < 0) return std::nullopt;
      out += char(high * 16 + low), i += 2;
    } else out += plus && s[i] == '+' ? ' ' : s[i];
  }
  return out;
}

std::optional<Fields> parseForm(std::string_view s) {
  Fields out;
  while (!s.empty()) {
    const size_t end = s.find('&');
    const std::string_view one = s.substr(0, end);
    s = end == std::string_view::npos ? std::string_view() : s.substr(end + 1);
    if (one.empty()) continue;
    const size_t eq = one.find('=');
    auto name = decode(one.substr(0, eq), true);
    auto value = decode(eq == std::string_view::npos ? std::string_view() : one.substr(eq + 1), true);
    if (!name || !value || find(out, *name) || out.size() == 16) return std::nullopt;
    out.emplace_back(std::move(*name), std::move(*value));
  }
  return out;
}

std::optional<uint32_t> number(const std::string* s) {
  uint32_t n = 0;
  if (!s || s->empty() || s->size() > 10) return std::nullopt;
  const auto r = std::from_chars(s->data(), s->data() + s->size(), n);
  if (r.ec != std::errc() || r.ptr != s->data() + s->size()) return std::nullopt;
  return n;
}

bool ownAddress(std::string_view h) {
  const size_t colon = h.find(':');
  if (colon != std::string_view::npos) {
    const std::string port(h.substr(colon + 1));
    if (!number(&port)) return false;
    h = h.substr(0, colon);
  }
  if (h.ends_with('.')) h.remove_suffix(1);
  const std::string name = lower(h);
  if (name == "localhost") return true;
  if (name.size() > 6 && name.ends_with(".local")) {
    for (char c : name) if (!digit(c) && !(c >= 'a' && c <= 'z') && c != '-' && c != '.') return false;
    return true;
  }
  int parts = 0;
  size_t digits = 0;
  uint32_t value = 0;
  for (size_t i = 0; i <= name.size(); i++) {
    if (i < name.size() && digit(name[i])) {
      value = value * 10 + uint32_t(name[i] - '0');
      if (++digits > 3 || value > 255) return false;
    } else if ((i == name.size() || name[i] == '.') && digits) parts++, digits = 0, value = 0;
    else return false;
  }
  return parts == 4;
}

bool foreign(const Request& r) {
  const std::string* host = find(r.headers, "host");
  const std::string* site = find(r.headers, "sec-fetch-site");
  return find(r.headers, "origin") || (site && *site != "none") || !host || !ownAddress(*host);
}

const char* reason(int s) {
  switch (s) {
    case 200: return "OK";
    case 400: return "Bad Request";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 408: return "Request Timeout";
    case 409: return "Conflict";
    case 413: return "Content Too Large";
    case 414: return "URI Too Long";
    case 431: return "Request Header Fields Too Large";
    case 500: return "Internal Server Error";
    case 501: return "Not Implemented";
    case 503: return "Service Unavailable";
    case 505: return "HTTP Version Not Supported";
    default: return "Error";
  }
}

std::string head(int status, std::string_view type, uint64_t length, std::string_view extra) {
  std::string s = "HTTP/1.1 " + std::to_string(status) + " " + reason(status) + "\r\nContent-Type: ";
  s.append(type).append("\r\nContent-Length: ").append(std::to_string(length));
  s.append("\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n").append(extra);
  return s.append("Connection: close\r\n\r\n");
}

}  // namespace http
