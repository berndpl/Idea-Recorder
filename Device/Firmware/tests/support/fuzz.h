// Random and damaged input for everything that takes bytes from outside. Any crash, overrun or undefined
// behavior is caught by the sanitizers; the checks here are about results that must hold for every input.
#pragma once
#include <cstdlib>
#include <cstring>
#include <random>

#include "core/audio/wav.h"
#include "core/ble/protocol.h"
#include "core/json/json.h"
#include "core/model/insights_json.h"
#include "core/model/networks.h"
#include "core/net/http_client.h"
#include "core/online/provider.h"
#include "core/online/split.h"
#include "core/radio/icy.h"
#include "core/sync/extension.h"
#include "core/sync/http.h"
#include "tests/support/fake_library.h"

namespace support {

class Fuzz {
 public:
  explicit Fuzz(uint32_t seed) : random_(seed) {}
  // One input for every parser. Returns the name of the first broken promise, or null.
  const char* round() {
    static const std::string samples[] = {
        model::toJson(FakeLibrary::insights("Fuzz")),
        "GET /api/notes?offset=0&limit=50 HTTP/1.1\r\nHost: 127.0.0.1:80\r\nAccept: */*\r\n\r\n",
        "POST /api/wifi HTTP/1.1\r\nHost: recorder.local\r\nContent-Type: application/x-www-form-urlencoded\r\nContent-Length: 32\r\n\r\npassword=example%2B1&ssid=My+Net",
        "get 7 4096 best", "delete 7 2030-01-02T03:04:05Z", "zone\nExample/Zone\n2030-01-02T03:04:05Z 60\n2030-03-31T01:00:00Z 120",
        "key\nsk-example-0123456789",
        "1\n8 16\nMy Net 1example-password", "ssid=a%00b&x=%zz", "[1,2.5e3,\"\\ud83c\\udf31\",{\"a\":null}]"};
    const std::string s = damage(samples[random_() % std::size(samples)]);
    if (const auto v = json::parse(s)) if (s.empty() || !json::parse(s + " ")) return "json: a space made it invalid";
    if (const auto in = model::insightsFromJson(s)) {
      const std::string once = model::toJson(*in);
      const auto again = model::insightsFromJson(once);
      if (!again || model::toJson(*again) != once) return "insights: did not survive writing";
      if (in->mark && !model::valid(*in->mark)) return "insights: accepted a wrong drawing";
    }
    http::Reader whole, parts;
    const auto a = whole.feed(s);
    auto b = http::Reader::State::More;
    for (size_t i = 0; i < s.size() && b == http::Reader::State::More;) {
      const size_t n = 1 + random_() % 40;
      b = parts.feed(std::string_view(s).substr(i, n)), i += n;
    }
    if (a != b || whole.status() != parts.status()) return "http: the result depends on how the bytes arrive";
    if (a == http::Reader::State::Done) {
      if (whole.request().body != parts.request().body || whole.request().path != parts.request().path) return "http: parts differ";
      if (whole.request().body.size() > http::kMaxBody) return "http: body over the limit";
      http::foreign(whole.request());
    }
    http::parseForm(s), http::ownAddress(s), http::validScreenshotName(s);
    const ble::Command c = ble::parse(s);
    if (c.verb != ble::Verb::Bad && s.size() > ble::kMaxCommand) return "ble: too long a command";
    if ((c.verb == ble::Verb::Get || c.verb == ble::Verb::Text || c.verb == ble::Verb::Delete) && !c.number) return "ble: number 0";
    const ext::Write w = ext::parseWrite(s);
    if (w.valid && s.size() > ext::kMaxWrite) return "extension: too long a value";
    if (w.valid && !w.remove && w.what == ext::Setting::Zone && timing::Zone::parse(w.zone.pack())->pack() != w.zone.pack()) return "zone: did not survive";
    const model::Networks n = model::Networks::unpack(s);
    if (n.all().size() > model::kMaxNetworks || model::Networks::unpack(n.pack()).pack() != n.pack()) return "networks: did not survive";
    return servers();
  }

 private:
  // What the provider and a radio station send, and what lies on the card.
  const char* servers() {
    static const std::string head = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n", bytes(60, 'x');
    static const std::string samples[] = {
        head + "Content-Length: 25\r\n\r\n{\"text\":\"An invented one\"}", head + "Transfer-Encoding: chunked\r\n\r\n5;a=b\r\nhello\r\n1A\r\nabcdefghijklmnopqrstuvwxyz\r\n0\r\nX: y\r\n\r\n",
        "HTTP/1.0 302 Found\r\nLocation: http://node.test/live\r\n\r\n", "ICY 200 OK\r\nicy-metaint: 16\r\n\r\n" + bytes, head + "\r\n" + bytes,
        "{\"text\":\"One two\",\"languages\":[{\"code\":\"en\"}],\"usage\":{\"seconds\":3}}",
        "{\"status\":\"completed\",\"model\":\"m\",\"output\":[{\"type\":\"message\",\"content\":[{\"type\":\"output_text\",\"text\":\"{\\\"title\\\":\\\"A\\\"}\"}]}]}",
        "{\"error\":{\"code\":\"insufficient_quota\",\"type\":\"x\"}}", "http://user@node.test:8000/live?x=1#y", online::waveHeader(40) + std::string(80, 'w')};
    const std::string s = damage(samples[random_() % std::size(samples)]);

    struct Line : net::Connection {                  // hands the bytes over in pieces of random size
      std::string s; size_t at = 0; std::mt19937& r;
      Line(std::string text, std::mt19937& random) : s(std::move(text)), r(random) {}
      int read(void* data, size_t size, int64_t) override {
        const size_t n = std::min({size, s.size() - at, size_t(1 + r() % 700)});
        std::memcpy(data, s.data() + at, n), at += n;
        return n ? int(n) : r() % 2 ? 0 : -1;
      }
      bool write(const void*, size_t, int64_t) override { return true; }
    };
    struct Air : net::Transport {
      const std::string& s; std::mt19937& r; int64_t t = 0;
      Air(const std::string& text, std::mt19937& random) : s(text), r(random) {}
      std::unique_ptr<net::Connection> connect(const std::string&, int, bool, int64_t) override { return std::make_unique<Line>(s, r); }
      int64_t ms() override { return t += 7; }
    } air(s, random_);
    uint8_t buffer[net::Client::kMinBuffer];
    net::Client client(air, buffer, sizeof buffer, [] { return false; });
    net::Request q;
    q.host = "node.test", q.redirects = 2, q.maxReply = 4096;
    net::Reply reply;
    std::string body;
    const net::Fault f = client.fetch(q, reply, body);
    if (body.size() > q.maxReply || (f != net::Fault::None && !body.empty())) return "http client: more than allowed";

    net::Url u;
    net::parseUrl(s, u);
    online::Transcription t;
    model::Insights in;
    std::string markdown;
    double cost = 0;
    online::readTranscription(s, t), online::readInsightsReply(s, "classic", in), online::readFormatReply(s, markdown, cost), online::problemOf(net::Fault::None, 429, s);

    std::string stream = s;
    radio::Icy icy(random_() % 4 ? 16 : 0);
    for (size_t i = 0; i < stream.size();) {
      const size_t n = std::min(stream.size() - i, size_t(1 + random_() % 300));
      if (icy.feed(reinterpret_cast<uint8_t*>(&stream[i]), n) > n) return "radio: more sound than came in";
      i += n;
    }
    radio::interval(s), radio::clean(s);

    if (s.size() < 100000) if (const auto v = audio::parseWav(uint32_t(s.size()), [&](uint32_t at, void* to, size_t n) {
      if (at > s.size() || n > s.size() - at) return false;
      std::memcpy(to, s.data() + at, n);
      return true;
    })) if (uint64_t(v->offset) + uint64_t(v->samples) * 2 > s.size()) return "wav: sound beyond the file";
    net::TextSource file(s);
    online::Wave wave;
    if (online::readWave(file, wave) && uint64_t(wave.offset) + uint64_t(wave.samples) * 2 > s.size()) return "wav for the provider: sound beyond the file";
    return nullptr;
  }
  std::string damage(std::string s) {
    if (random_() % 16 == 0) { s.resize(random_() % 200); for (char& c : s) c = char(random_()); return s; }
    for (uint32_t i = random_() % 5; i > 0 && !s.empty(); i--) {
      const size_t at = random_() % s.size();
      static constexpr std::string_view signs = "\"\\{}[]:,%&=+ \r\n\0\xff\xc3-0129eE.";
      switch (random_() % 6) {
        case 0: s[at] = char(random_()); break;
        case 1: s.erase(at, 1 + random_() % 8); break;
        case 2: s.insert(at, 1, signs[random_() % signs.size()]); break;
        case 3: s.insert(at, s.substr(random_() % s.size(), random_() % 60)); break;
        case 4: s.resize(at); break;
        default: s.insert(at, std::string(random_() % 8000, signs[random_() % signs.size()]));
      }
    }
    return s;
  }
  std::mt19937 random_;
};

}  // namespace support
