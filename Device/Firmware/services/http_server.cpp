#include "services/http_server.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>

#include "core/json/json.h"
#include "core/model/insights_json.h"
#include "services/library_format.h"
#include "core/time/zone.h"

namespace services {

namespace {
constexpr uint32_t kPage = 50;
constexpr size_t kMomentsBytes = 128 * 1024;         // more than an hour with four Moments a second
constexpr size_t kKeep = 48 * 1024;                 // a page up to this size is sent as it was built
constexpr size_t kChunk = 4096;
constexpr int64_t kPatience = 30 * 1000, kLeastPerMs = 2;   // slower than 2 KB/s after 30 s: given up
constexpr const char* kText = "text/plain; charset=utf-8";

// Frees the slot for large files however the function ends.
class Slot {
 public:
  explicit Slot(std::atomic<bool>& taken) : taken_(taken), mine_(!taken.exchange(true)) {}
  ~Slot() { if (mine_) taken_ = false; }
  Slot(const Slot&) = delete;
  Slot& operator=(const Slot&) = delete;
  bool mine() const { return mine_; }
 private:
  std::atomic<bool>& taken_;
  bool mine_;
};
}  // namespace

HttpServer::HttpServer(platform::Board& board, Library& library, Connection& connection, SyncHost& host, int port)
    : board_(board), library_(library), connection_(connection), host_(host), port_(port),
      lock_(board.tasks().mutex()), accepting_(board.tasks().mutex()), wake_(board.tasks().signal()) {}

void HttpServer::start(size_t stackBytes) {
  static const char* const names[kTasks] = {"http1", "http2", "http3"};
  for (int i = 0; i < kTasks; i++)
    board_.tasks().start(names[i], platform::Priority::Low, stackBytes, [this, i] { for (;;) run(i); });
}

void HttpServer::serve(bool on) {
  platform::Lock hold(*lock_);
  on_ = on;
  if (on) {
    if (!listener_) listener_ = board_.net().listen(port_);
    wake_->set();
    return;
  }
  if (listener_) listener_->close();
  listener_.reset();
  for (auto& s : streams_) if (s) s->close();
}

void HttpServer::run(int slot) {
  std::shared_ptr<platform::Stream> stream;
  {
    platform::Lock turn(*accepting_);               // one task waits at the port, the others behind it
    std::shared_ptr<platform::Listener> listener;
    {
      platform::Lock hold(*lock_);
      if (on_ && !listener_) listener_ = board_.net().listen(port_);
      listener = listener_;
    }
    if (!listener) { wake_->wait(1000); return; }
    stream = listener->accept(1000);
    if (!stream) return;
    platform::Lock hold(*lock_);
    if (!on_) return stream->close();
    streams_[slot] = stream;
  }
  handle(*stream);
  stream->close();
  platform::Lock hold(*lock_);
  streams_[slot].reset();
}

bool HttpServer::moving() { return active_ > 0 && board_.clock().ms() - lastProgress_ < kStall; }

bool HttpServer::tooSlow(int64_t began, uint64_t sent) const {
  const int64_t took = board_.clock().ms() - began;
  return active_ == kTasks && took > kCrowdedAfter && int64_t(sent) < took * kCrowdedPerMs;
}
bool HttpServer::send(platform::Stream& s, std::string_view bytes) {
  const int64_t began = board_.clock().ms();
  uint64_t sent = 0;
  // In pieces, so that the limit is about a reader that stalls and not about a slow one.
  while (!bytes.empty()) {
    const std::string_view piece = bytes.substr(0, kChunk);
    if (!s.write(piece.data(), piece.size(), active_ == kTasks ? kCrowdedStall : kStall) || tooSlow(began, sent += piece.size())) return false;
    lastProgress_ = board_.clock().ms();
    bytes.remove_prefix(piece.size());
  }
  return true;
}
bool HttpServer::reply(platform::Stream& s, int status, std::string_view type, std::string_view body, std::string_view extra) {
  std::string all = http::head(status, type, body.size(), extra);
  if (body.size() < kChunk) return send(s, all.append(body));
  return send(s, all) && send(s, body);
}
bool HttpServer::say(platform::Stream& s, int status, std::string_view sentence) {
  return reply(s, status, kText, sentence, status == 503 ? "Retry-After: 5\r\n" : status == 405 ? "Allow: GET, POST\r\n" : "");
}

void HttpServer::handle(platform::Stream& s) {
  http::Reader reader;
  char buffer[1024];
  const int64_t end = board_.clock().ms() + kRequest;
  auto state = http::Reader::State::More;
  struct Counting {
    std::atomic<int>& n;
    explicit Counting(std::atomic<int>& count) : n(count) { n++; }
    ~Counting() { n--; }
  };
  const Counting busy(active_);
  for (Counting me(reading_); state == http::Reader::State::More;) {
    // Connections that never ask for anything must not keep the Ideas app away: with all tasks waiting like this, the
    // last one to come has little time in all, also if it sends a byte now and then. Ordinary requests arrive in one piece
    // right after the connection.
    const int64_t left = (reading_ == kTasks ? end - kRequest + kCrowded : end) - board_.clock().ms();
    const int n = left > 0 ? s.read(buffer, sizeof buffer, left) : -1;
    if (n <= 0) {
      if (n < 0 && reader.started()) say(s, 408, "The request took too long.");
      return;
    }
    state = reader.feed({buffer, size_t(n)});
  }
  if (state == http::Reader::State::Bad) {
    static constexpr std::string_view sentence = "The Recorder could not read this request.";
    if (!say(s, reader.status(), sentence)) return;
    // Take what is still coming, or the other side may lose the answer. Bounded in size and time.
    for (int i = 0; i < 64 && s.read(buffer, sizeof buffer, 200) > 0;) i++;
    return;
  }
  lastRequest_ = lastProgress_ = board_.clock().ms();   // an open connection without a request is no work (REQ-PWR-3)
  route({s, reader.request()});
}

void HttpServer::route(const Call& c) {
  const http::Request& r = c.request;
  if (http::foreign(r)) { say(c.stream, 403, "Requests from websites are not allowed."); return; }
  struct Route { const char* path; bool post; void (*run)(HttpServer&, const Call&); };
  static const Route routes[] = {
      {"/api/notes", false, [](HttpServer& h, const Call& k) { h.notes(k); }},
      {"/txt", false, [](HttpServer& h, const Call& k) { h.file(k, Part::Text, kText); }},
      {"/md", false, [](HttpServer& h, const Call& k) { h.file(k, Part::Formatted, "text/markdown; charset=utf-8"); }},
      {"/wav", false, [](HttpServer& h, const Call& k) { h.file(k, Part::Audio, "audio/wav"); }},
      {"/mp3", false, [](HttpServer& h, const Call& k) { h.file(k, Part::Compact, "audio/mpeg"); }},
      {"/screenshot", false, [](HttpServer& h, const Call& k) { h.screenshot(k); }},
      {"/api/screenshots", false, [](HttpServer& h, const Call& k) {
         if (h.library_.state() == CardState::Missing) { h.say(k.stream, 503, "The card cannot be read right now."); return; }
         std::string out;
         json::Writer w(out);
         w.object().key("items").array();
         for (const Screenshot& s : h.library_.screenshots())
           if (http::validScreenshotName(s.name)) w.object().member("name", s.name).member("size", s.size).endObject();
         w.endArray().endObject();
         h.json(k.stream, out);
       }},
      {"/api/device", false, [](HttpServer& h, const Call& k) { h.device(k); }},
      {"/api/radio", true, [](HttpServer& h, const Call& k) {
         const auto n = http::number(http::find(k.request.query, "station"));
         if (!n || *n >= h.host_.stations().size()) h.say(k.stream, 400, "There is no such radio station.");
         else if (!h.host_.setStation(int(*n))) h.say(k.stream, 503, "The station could not be saved. Try again.");
         else h.json(k.stream, "{\"station\":" + std::to_string(*n) + "}");
       }},
      {"/api/reflection", true, [](HttpServer& h, const Call& k) {
         const std::string* id = http::find(k.request.query, "perspective");
         if (!id || (*id != "classic" && *id != "pressure-test" && *id != "decided-open")) h.say(k.stream, 400, "This reflection style is unknown.");
         else if (!h.host_.setPerspective(*id)) h.say(k.stream, 503, "The style could not be saved. Try again.");
         else h.json(k.stream, "{\"perspective\":\"" + *id + "\"}");
       }},
      {"/api/wifi", true, [](HttpServer& h, const Call& k) {
         const auto form = http::parseForm(k.request.body);
         const std::string* name = form ? http::find(*form, "ssid") : nullptr;
         const std::string* password = form ? http::find(*form, "password") : nullptr;
         h.network(k, name ? h.connection_.save(*name, password ? *password : "") : NetworkChange::Invalid);
       }},
      {"/api/wifi/remove", true, [](HttpServer& h, const Call& k) {
         const auto form = http::parseForm(k.request.body);
         const std::string* name = form ? http::find(*form, "ssid") : nullptr;
         h.network(k, name ? h.connection_.remove(*name) : NetworkChange::Unknown);
       }},
      {"/api/openai-key", true, [](HttpServer& h, const Call& k) {
         const auto form = http::parseForm(k.request.body);
         const std::string* key = form ? http::find(*form, "key") : nullptr;
         if (!key || !ext::validKey(*key)) h.say(k.stream, 400, "This does not look like an API key. It starts with sk-.");
         else if (!h.host_.setKey(*key)) h.say(k.stream, 503, "The key could not be saved. Try again.");
         else h.json(k.stream, h.openai());
       }},
      {"/api/openai-key/remove", true, [](HttpServer& h, const Call& k) {
         if (!h.host_.setKey("")) h.say(k.stream, 503, "The key could not be removed. Try again.");
         else h.json(k.stream, h.openai());
       }},
      {"/api/openai-key/check", true, [](HttpServer& h, const Call& k) {
         switch (h.host_.checkKey()) {
           case KeyCheck::Started: h.json(k.stream, h.openai()); break;
           case KeyCheck::NoKey: h.say(k.stream, 409, "No API key is saved."); break;
           case KeyCheck::Busy: h.say(k.stream, 503, "The Recorder is busy. Try again in a moment."); break;
         }
       }},
  };
  for (const Route& one : routes) {
    if (r.path != one.path) continue;
    if (r.method != (one.post ? "POST" : "GET")) { say(c.stream, 405, "The Recorder does not support this."); return; }
    return one.run(*this, c);
  }
  say(c.stream, 404, "There is nothing here. The Recorder is read by the Ideas app.");
}

// ---- Notes --------------------------------------------------------------------

bool HttpServer::noteJson(const model::Note& n, std::string& out, bool whole) {
  json::Writer w(out);
  w.object().member("num", n.number).member("hasText", n.text == model::TextState::Done);
  w.member("createdUtc", n.created ? timing::isoUtc(n.created) : "");
  const Origin origin = host_.origin(n);
  if (!origin.model.empty()) w.member("model", origin.model);
  if (!origin.languages.empty()) w.member("languages", origin.languages);
  if (host_.makesInsights(n)) w.member("makesInsights", true);
  if (n.insights && whole) {
    std::string text;
    // Data that cannot be read for the moment gives 503: a note with fields missing would look like a new one (X-READ-1).
    // But a file that is gone, damaged or far too long stays so, and must not hold back every other note for good. The
    // library then takes it off the list of what the note has.
    if (!library_.readText(n.number, Part::Insights, text, model::kInsightsBytes)) {
      model::Note again;
      if (!library_.find(n.number, again) || (again.insights && !library_.read(n.number, Part::Insights))) return false;
    } else if (const auto insights = model::insightsFromJson(text)) {
      w.key("insights"), model::write(w, *insights);
    }
  }
  if (n.formatted || !origin.skipped.empty()) {
    w.key("markdown").object();
    if (!origin.formattedBy.empty()) w.member("model", origin.formattedBy);
    if (origin.formattedCost) w.member("estimatedCostUSD", *origin.formattedCost);
    if (!origin.skipped.empty()) w.member("skipped", origin.skipped);
    if (origin.translated) w.member("translated", true);
    w.endObject();
  }
  if (n.text == model::TextState::NoSpeech) w.member("noSpeech", true);
  // Milliseconds from the start (REQ-MOM-2). The app ignores them today, so Moments that cannot be read are left out.
  if (std::string text; n.moments && whole && library_.readText(n.number, Part::Moments, text, kMomentsBytes) &&
                        text.find_first_not_of("0123456789,") == std::string::npos) {
    w.key("moments").array();
    for (size_t at = 0; at < text.size();) {
      const size_t end = std::min(text.find(',', at), text.size());
      w.value(uint32_t(std::strtoul(text.c_str() + at, nullptr, 10))), at = end + 1;
    }
    w.endArray();
  }
  w.endObject();
  return true;
}

void HttpServer::forget(const Counted& wrong) {
  platform::Lock hold(*lock_);
  for (Counted& c : counted_) if (c.offset == wrong.offset && c.limit == wrong.limit) c.length = 0;
}

void HttpServer::notes(const Call& c) {
  const auto field = [&](const char* name, uint32_t otherwise) {
    const std::string* text = http::find(c.request.query, name);
    return text ? http::number(text) : std::optional(otherwise);
  };
  const auto offset = field("offset", 0), asked = field("limit", kPage);
  if (!offset || !asked || !*asked) { say(c.stream, 400, "The page of notes was not named correctly."); return; }
  const uint32_t limit = std::min(*asked, kPage);
  const auto busy = [&] { say(c.stream, 503, "The notes cannot be read right now."); };

  // Total and rows must describe the same list.
  std::vector<model::Note> rows;
  uint32_t total = 0, revision = 0;
  bool steady = false;
  for (int tries = 0; tries < 3 && !steady; tries++) {
    revision = library_.revision(), total = library_.count();
    rows.clear();
    const uint32_t here = *offset < total ? std::min(limit, total - *offset) : 0;
    const CardState card = library_.state();
    if (card == CardState::Missing || card == CardState::Foreign || (here && !library_.list(*offset, here, rows))) return busy();
    steady = library_.revision() == revision && rows.size() == here;
  }
  if (!steady) return busy();

  // The length has to be known before the first byte, and a note that cannot be read must give 503 instead of a
  // shorter list. So the page is built once to count it. It is kept while it is small. A larger one is built again,
  // note by note, so that memory use stays the same however much was written about 50 notes.
  std::string page = "{\"total\":" + std::to_string(total) + ",\"offset\":" + std::to_string(*offset) + ",\"limit\":" + std::to_string(limit) + ",\"items\":[";
  const std::string start = page, end = "]}";
  uint64_t length = start.size() + end.size();
  bool kept = true;
  std::string one;
  // The app asks again every few minutes, mostly for the same page. Counting it means reading the insights of 50 notes,
  // about 1 s with a slow card. So the length is remembered for as long as nothing in it can have changed: neither the
  // card's list nor what the settings add to each note.
  Counted now{revision, *offset, limit, 0, 0};
  for (const model::Note& n : rows) one.clear(), noteJson(n, one, false), now.others = crc32(one.data(), one.size(), now.others);
  {
    platform::Lock hold(*lock_);
    for (const Counted& c0 : counted_) if (c0.length && c0.revision == now.revision && c0.offset == now.offset && c0.limit == now.limit && c0.others == now.others) now.length = c0.length;
    if (now.length && now == firstIs_) page = first_;
  }
  if (now.length && page.size() == now.length) { json(c.stream, page); return; }
  for (size_t i = 0; i < rows.size() && !now.length; i++) {
    one = i ? "," : "";
    if (!noteJson(rows[i], one)) return busy();
    length += one.size();
    if (kept && page.size() + one.size() > kKeep) kept = false, page = std::string();
    if (kept) page += one;
  }
  if (now.length) length = now.length, kept = false;
  else if (now.length = length; library_.revision() == revision && (!kept || !now.offset)) {
    // The first page is kept whole if it is small: the app asks for it most, and then the card is not needed at all.
    // Other small pages are built each time: they can still become a 503 when a note cannot be read.
    platform::Lock hold(*lock_);
    counted_[nextCounted_++ % std::size(counted_)] = now;
    if (!now.offset) {                               // one piece of memory, for good. Views: a string would be moved in, and its memory with it
      firstIs_ = kept ? now : Counted{};
      first_.reserve(kKeep + 8);
      first_.assign(kept ? std::string_view(page) : std::string_view()), first_.append(kept ? std::string_view(end) : std::string_view());
    }
  }
  if (kept) { json(c.stream, page += end); return; }
  uint64_t sent = start.size() + end.size();
  const int64_t began = board_.clock().ms();
  if (!send(c.stream, http::head(200, "application/json", length) + start)) return;
  for (size_t i = 0; i < rows.size(); i++) {
    one = i ? "," : "";
    // Changed since it was counted: the page ends short, which the app discards, and the next pass is right again.
    if (!noteJson(rows[i], one) || (sent += one.size()) > length) return forget(now);
    if (!send(c.stream, one) || tooSlow(began, sent)) return;
  }
  if (sent == length) send(c.stream, end);
  else forget(now);
}

void HttpServer::file(const Call& c, Part part, const char* type) {
  const auto n = http::number(http::find(c.request.query, "num"));
  model::Note note;
  if (!n || !*n) { say(c.stream, 400, "The note was not named correctly."); return; }
  const CardState card = library_.state();
  const bool known = library_.find(*n, note);
  if (!known && (card == CardState::Missing || card == CardState::Foreign)) { say(c.stream, 503, "The card cannot be read right now."); return; }
  const bool there = known && (part == Part::Audio     ? note.audioBytes > 0
                               : part == Part::Compact ? note.compact
                               : part == Part::Text    ? note.text == model::TextState::Done : note.formatted);
  if (!there) { say(c.stream, 404, "This note has no such file."); return; }
  const auto reader = library_.read(*n, part);
  if (!reader) { say(c.stream, 503, "The file cannot be read right now."); return; }
  copy(c, *reader, type, *n);
}

void HttpServer::screenshot(const Call& c) {
  const std::string* name = http::find(c.request.query, "name");
  if (!name || !http::validScreenshotName(*name)) { say(c.stream, 404, "There is no such screenshot."); return; }
  const auto reader = library_.readScreenshot(*name);
  if (!reader) {
    const bool card = library_.state() != CardState::Missing;
    say(c.stream, card ? 404 : 503, card ? "There is no such screenshot." : "The card cannot be read right now.");
    return;
  }
  copy(c, *reader, "image/png", 0);
}

void HttpServer::copy(const Call& c, Reader& reader, const char* type, uint32_t note) {
  std::optional<Slot> slot;
  if (reader.size() > kLarge && !slot.emplace(large_).mine()) { say(c.stream, 503, "Another file is being sent."); return; }
  std::string buffer(kChunk, '\0');
  uint32_t left = reader.size();
  // The first piece is read before the header, so that a card error can still be answered with 503.
  int got = left ? reader.read(buffer.data(), std::min<size_t>(kChunk, left)) : 0;
  if (left && got <= 0) { say(c.stream, 503, "The file cannot be read right now."); return; }
  if (note) host_.sync(SyncEvent::Started, note);
  bool ok = send(c.stream, http::head(200, type, reader.size()));
  const int64_t began = board_.clock().ms();
  while (ok && left) {
    ok = got > 0 && uint32_t(got) <= left && send(c.stream, {buffer.data(), size_t(got)});
    // Whoever takes a few bytes now and then would hold a task, and keep the device awake, for hours.
    const int64_t took = board_.clock().ms() - began, gone = reader.size() - left + uint32_t(std::max(got, 0));
    ok = ok && (took < kPatience || gone >= took * kLeastPerMs);
    if (!ok) break;                                 // the app sees fewer bytes than announced and tries again
    left -= uint32_t(got);
    if (left) got = reader.read(buffer.data(), std::min<size_t>(kChunk, left));
  }
  if (note) host_.sync(ok ? SyncEvent::Delivered : SyncEvent::Stopped, note);
}

// ---- Device and settings --------------------------------------------------------

std::string HttpServer::openai() {
  const KeyState k = host_.key();
  std::string out;
  json::Writer w(out);
  w.object().member("configured", k.configured);
  if (k.configured) {
    w.member("hint", std::string_view(k.hint).substr(k.hint.size() > 4 ? k.hint.size() - 4 : 0)).member("status", k.status);
    if (k.checked) w.member("checked", k.checked);
    w.member("checking", k.checking);
  }
  w.endObject();
  return out;
}
std::string HttpServer::saved() {
  std::string out;
  json::Writer w(out);
  w.object().member("saved", connection_.saved()).endObject();
  return out;
}
void HttpServer::network(const Call& c, NetworkChange change) {
  switch (change) {
    case NetworkChange::Ok: json(c.stream, saved()); break;
    case NetworkChange::Invalid: say(c.stream, 400, "A network name has 1 to 32 characters, a password none or 8 to 63."); break;
    case NetworkChange::Full: say(c.stream, 409, "Five networks are saved already. Remove one first."); break;
    case NetworkChange::Unknown: say(c.stream, 404, "This network is not saved."); break;
    case NetworkChange::Last: say(c.stream, 409, "The last network cannot be removed here."); break;
    case NetworkChange::Failed: say(c.stream, 503, "The change could not be saved. Try again."); break;
  }
}

void HttpServer::device(const Call& c) {
  Usage u;
  const CardState card = library_.state();
  const bool readable = card == CardState::Ready || card == CardState::ReadOnly;
  if (readable && !library_.usage(u)) { say(c.stream, 503, "The card cannot be read right now."); return; }
  const ConnectionState link = connection_.state();
  std::string out;
  json::Writer w(out);
  w.object().member("name", host_.name()).key("storage").object();
  // Without a card the totals are 0, so that networks and key can still be managed in the app.
  w.member("total", u.total).member("used", u.total > u.free ? u.total - u.free : 0);
  w.member("audio", u.recordings).member("generated", u.generated).member("screenshots", u.screenshots).member("other", u.other);
  static const std::pair<Part, const char*> parts[] = {{Part::Audio, "wav"},          {Part::Moments, "moments"},     {Part::Compact, "mp3"},
                                                       {Part::Text, "transcript"},    {Part::Formatted, "formatted"}, {Part::Insights, "insights"}};
  w.key("parts").object();
  for (const auto& [part, name] : parts) w.member(name, u.parts[int(part)]);
  w.member("screenshots", u.screenshots).endObject().endObject();
  w.key("wifi").object().member("saved", connection_.saved());
  if (link.up) w.member("ssid", link.network).member("rssi", link.rssi).member("ip", link.address);
  w.endObject();
  if (const int percent = host_.battery(); percent >= 0) w.member("battery", percent);
  w.key("radio").object().member("station", host_.station()).member("stations", host_.stations()).endObject();
  w.key("reflection").object().member("perspective", host_.perspective()).endObject();
  w.endObject();
  out.pop_back();
  json(c.stream, out + ",\"openai\":" + openai() + "}");
}

}  // namespace services
