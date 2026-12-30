#include "core/net/http_client.h"

#include <algorithm>
#include <charconv>
#include <cstring>

namespace net {

int TextSource::read(uint32_t offset, void* data, size_t size) {
  if (offset >= text_.size()) return 0;
  const size_t n = std::min(size, size_t(text_.size() - offset));
  std::memcpy(data, text_.data() + offset, n);
  return int(n);
}

std::string lower(std::string_view s) {
  std::string out(s);
  for (char& c : out) if (c >= 'A' && c <= 'Z') c = char(c + 32);
  return out;
}

bool parseUrl(std::string_view s, Url& out) {
  Url u;
  if (s.starts_with("https://")) u.encrypted = true, u.port = 443, s.remove_prefix(8);
  else if (s.starts_with("http://")) s.remove_prefix(7);
  else return false;
  const size_t slash = s.find('/');
  std::string_view host = s.substr(0, slash);
  if (slash != std::string_view::npos) u.target = std::string(s.substr(slash, s.find('#') == std::string_view::npos ? s.size() : s.find('#') - slash));
  if (const size_t colon = host.find(':'); colon != std::string_view::npos) {
    const std::string_view port = host.substr(colon + 1);
    const auto r = std::from_chars(port.data(), port.data() + port.size(), u.port);
    if (port.empty() || r.ec != std::errc() || r.ptr != port.data() + port.size() || u.port < 1 || u.port > 65535) return false;
    host = host.substr(0, colon);
  }
  if (host.empty() || host.size() > 253 || u.target.size() > 1024) return false;
  for (const char c : host) if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-' || c == '.' || c == '_')) return false;
  for (const char c : u.target) if (uint8_t(c) <= ' ' || uint8_t(c) == 127) return false;
  u.host = std::string(host);
  out = std::move(u);
  return true;
}

std::string_view Reply::header(std::string_view name) const {
  for (const auto& [key, value] : headers) if (key == name) return value;
  return {};
}

Fault Client::send(const Request& r) {
  std::string h = r.method + " " + r.target + " HTTP/1.1\r\nHost: " + r.host;
  if (r.port != (r.encrypted ? 443 : 80)) h += ":" + std::to_string(r.port);
  h += "\r\nConnection: close\r\nUser-Agent: Recorder\r\n";
  for (const auto& [name, value] : r.headers) {
    // A line break inside a value, such as a damaged key, would add headers of its own.
    if (value.find_first_of("\r\n") != std::string::npos) return Fault::Source;
    h += name + ": " + value + "\r\n";
  }
  if (r.body) h += "Content-Length: " + std::to_string(r.body->size()) + "\r\n";
  h += "\r\n";
  const int64_t until = t_.ms() + r.sendMs;
  if (!c_->write(h.data(), h.size(), kWriteMs)) return Fault::Cut;
  const uint32_t total = r.body ? r.body->size() : 0;
  for (uint32_t at = 0; at < total;) {
    if (cancelled_()) return Fault::Cancelled;
    const int64_t left = until - t_.ms();
    if (left <= 0) return Fault::Timeout;
    const int n = r.body->read(at, buffer_, std::min(size_, size_t(total - at)));
    if (n <= 0) return Fault::Source;
    if (!c_->write(buffer_, size_t(n), std::min(left, kWriteMs))) return Fault::Cut;
    at += uint32_t(n);
  }
  return Fault::None;
}

Fault Client::fill(int64_t until) {
  if (from_ == to_) from_ = to_ = 0;
  for (;;) {
    if (cancelled_()) return Fault::Cancelled;
    const int64_t start = t_.ms(), slice = std::min(kSliceMs, until - start);
    if (slice <= 0) return Fault::Timeout;
    const int n = c_->read(buffer_ + to_, size_ - to_, slice);
    if (n > 0) return to_ += size_t(n), Fault::None;
    if (n == 0) return Fault::Cut;
    // A stream reports an error and the end of its limit alike (platform::Stream), so time must tell them
    // apart: an error returns early. System ticks of up to 10 ms make that impossible for short waits. After
    // one of those nothing is concluded; whoever waits longer next, or counts the silence, finds a dead link.
    if (slice < kTellableMs) return Fault::Timeout;
    if (t_.ms() - start < slice / 2) return Fault::Cut;
  }
}

Fault Client::line(std::string& out, int64_t until) {
  out.clear();
  for (;;) {
    if (from_ == to_) if (const Fault f = fill(until); f != Fault::None) return f;
    const char c = char(buffer_[from_++]);
    if (++headerBytes_ > kHeaderBytes) return Fault::Broken;
    if (c == '\n') {
      if (!out.empty() && out.back() == '\r') out.pop_back();
      return Fault::None;
    }
    out += c;
  }
}

Fault Client::head(Reply& reply, int64_t until) {
  std::string l;
  for (;;) {
    reply = {};
    if (const Fault f = line(l, until); f != Fault::None) return f;
    // Older radio servers answer "ICY 200 OK".
    const size_t space = l.find(' ');
    if (!(l.starts_with("HTTP/1.") || l.starts_with("ICY ")) || space == std::string::npos || l.size() < space + 4) return Fault::Broken;
    const auto r = std::from_chars(l.data() + space + 1, l.data() + space + 4, reply.status);
    if (r.ec != std::errc() || r.ptr != l.data() + space + 4 || reply.status < 100 || (l.size() > space + 4 && l[space + 4] != ' ')) return Fault::Broken;
    for (;;) {
      if (const Fault f = line(l, until); f != Fault::None) return f;
      if (l.empty()) break;
      const size_t colon = l.find(':');
      if (colon == std::string::npos || colon == 0 || reply.headers.size() >= 64) return Fault::Broken;
      size_t a = colon + 1, b = l.size();
      while (a < b && (l[a] == ' ' || l[a] == '\t')) a++;
      while (b > a && (l[b - 1] == ' ' || l[b - 1] == '\t')) b--;
      reply.headers.emplace_back(lower(std::string_view(l).substr(0, colon)), l.substr(a, b - a));
    }
    if (reply.status >= 200) break;  // 1xx announces the real answer
  }
  ended_ = false, firstChunk_ = true, left_ = 0;
  const std::string_view length = reply.header("content-length"), coding = reply.header("transfer-encoding");
  int lengths = 0;
  for (const auto& h : reply.headers) lengths += h.first == "content-length";
  if (!coding.empty()) {
    if (lower(coding) != "chunked" || lengths) return Fault::Broken;
    framing_ = Framing::Chunked;
  } else if (lengths) {
    const auto r = std::from_chars(length.data(), length.data() + length.size(), left_);
    if (lengths > 1 || length.empty() || r.ec != std::errc() || r.ptr != length.data() + length.size()) return Fault::Broken;
    framing_ = Framing::Sized;
    ended_ = left_ == 0;
  } else {
    framing_ = Framing::UntilClose;
  }
  if (reply.status == 204 || reply.status == 304) ended_ = true;
  return Fault::None;
}

Fault Client::open(const Request& first, Reply& reply) {
  Request r = first;
  for (int hop = 0;; hop++) {
    reply = {};
    from_ = to_ = headerBytes_ = 0;
    if (cancelled_()) return Fault::Cancelled;
    c_.reset();
    c_ = t_.connect(r.host, r.port, r.encrypted, kConnectMs);
    if (cancelled_()) return c_.reset(), Fault::Cancelled;
    if (!c_) return Fault::Connect;
    Fault f = send(r);
    // A server may refuse early, for example a wrong key, and stop reading. Its answer says why.
    if (f == Fault::None) f = head(reply, t_.ms() + r.replyMs);
    else if (f == Fault::Cut && r.body && head(reply, t_.ms() + 2 * kSliceMs) == Fault::None && reply.status >= 400) f = Fault::None;
    if (f != Fault::None) return c_.reset(), f;
    const bool moved = reply.status == 301 || reply.status == 302 || reply.status == 303 || reply.status == 307 || reply.status == 308;
    if (!moved) return Fault::None;
    c_.reset();
    const std::string to(reply.header("location"));
    Url u;
    if (hop >= r.redirects || r.body) return Fault::Redirect;
    if (to.starts_with("/") && !to.starts_with("//")) r.target = to;
    else if (parseUrl(to, u) && (u.encrypted || !r.encrypted)) r.host = u.host, r.port = u.port, r.target = u.target, r.encrypted = u.encrypted;
    else return Fault::Redirect;
  }
}

Fault Client::body(void* data, size_t size, int64_t until, size_t& got) {
  got = 0;
  if (ended_ || !size) return Fault::None;
  if (framing_ == Framing::Chunked && left_ == 0) {
    // The limit applies until the length line begins; its rest follows at once or the connection is dead.
    if (from_ == to_) if (const Fault f = fill(until); f != Fault::None) return f;
    until = std::max(until, t_.ms() + kWriteMs);
    std::string l;
    headerBytes_ = 0;
    if (!firstChunk_) {
      if (const Fault f = line(l, until); f != Fault::None) return f;
      if (!l.empty()) return Fault::Broken;
    }
    if (const Fault f = line(l, until); f != Fault::None) return f;
    firstChunk_ = false;
    const size_t digits = std::min(l.find_first_of("; "), l.size());
    const auto r = std::from_chars(l.data(), l.data() + digits, left_, 16);
    if (!digits || digits > 8 || r.ec != std::errc() || r.ptr != l.data() + digits) return Fault::Broken;
    if (left_ == 0) {
      do if (const Fault f = line(l, until); f != Fault::None) return f; while (!l.empty());
      ended_ = true;
      return Fault::None;
    }
  }
  if (from_ == to_) {
    const Fault f = fill(until);
    if (f == Fault::Cut && framing_ == Framing::UntilClose) return ended_ = true, Fault::None;
    if (f != Fault::None) return f;
  }
  size_t n = std::min(size, to_ - from_);
  if (framing_ != Framing::UntilClose) n = size_t(std::min<uint64_t>(n, left_)), left_ -= n;
  std::memcpy(data, buffer_ + from_, n);
  from_ += n, got = n;
  if (framing_ == Framing::Sized && left_ == 0) ended_ = true;
  return Fault::None;
}

Fault Client::read(void* data, size_t size, int64_t limitMs, size_t& got) {
  got = 0;
  if (!c_) return Fault::Cut;
  const int64_t until = t_.ms() + limitMs;
  const Fault f = body(data, size, until, got);
  // Waiting for data may be repeated. A pause inside a chunk's length line has waited longer, and lost its place.
  return f != Fault::Timeout ? f : t_.ms() >= until + kWriteMs / 2 ? Fault::Cut : Fault::None;
}

Fault Client::fetch(const Request& r, Reply& reply, std::string& out) {
  out.clear();
  Fault f = open(r, reply);
  const int64_t until = t_.ms() + r.replyMs;
  if (f == Fault::None && framing_ == Framing::Sized && left_ > r.maxReply) f = Fault::TooBig;
  char part[512];
  while (f == Fault::None && !ended_) {
    size_t got = 0;
    f = body(part, sizeof part, until, got);
    if (out.size() + got > r.maxReply) f = Fault::TooBig;
    else out.append(part, got);
  }
  c_.reset();
  if (f != Fault::None) out.clear();
  return f;
}

}  // namespace net
