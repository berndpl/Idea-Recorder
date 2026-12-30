#include "services/ble_link.h"

#include <algorithm>

namespace services {

using platform::Characteristic;

namespace {
constexpr size_t kInbox = 32;
constexpr int kBurst = 16;                          // packets for one app before the next one gets its turn
constexpr uint32_t kRate = 16000;
}  // namespace

BleLink::BleLink(platform::Board& board, Library& library, Connection& connection, DeviceSettings& settings, SyncHost& host)
    : board_(board), library_(library), connection_(connection), settings_(settings), host_(host),
      lock_(board.tasks().mutex()), wake_(board.tasks().signal()) {}

bool BleLink::start(size_t stackBytes) {
  board_.tasks().start("ble", platform::Priority::Low, stackBytes, [this] { for (;;) if (const int64_t wait = step()) wake_->wait(wait); });
  return board_.bluetooth().start(host_.name(), *this);
}

// ---- On the Bluetooth task: copy and signal ---------------------------------------

void BleLink::post(Message m) {
  {
    platform::Lock hold(*lock_);
    // A flood may lose writes, but never the news that a peer came, paired or left.
    if (m.what == What::Written && inbox_.size() >= kInbox) return;
    inbox_.push_back(std::move(m));
  }
  wake_->set();
}
void BleLink::connected(int peer) { post({What::Connected, peer, {}, {}}); }
void BleLink::disconnected(int peer) { post({What::Gone, peer, {}, {}}); }
void BleLink::paired(int peer, bool ok) { if (ok) post({What::Paired, peer, {}, {}}); }
void BleLink::written(int peer, Characteristic c, std::string_view value) {
  post({What::Written, peer, c, std::string(value.substr(0, ext::kMaxWrite + 1))});
}
std::string BleLink::valueOf(int peer, Characteristic c) {
  switch (c) {
    case Characteristic::SetupStatus: {
      const std::string s = connection_.statusFor(peer);
      // Today's app enables its Send button only after it has seen `ready`. A phone that links again, or opens the
      // sheet again, after an attempt reads the result first, so `ready` follows it while Connect is open.
      if (connect::isFinal(s)) post({What::Ready, peer, {}, {}});
      return s;
    }
    case Characteristic::NearbyNetworks: return connection_.nearby();
    case Characteristic::Extension: return settings_.describe();
    default: return {};
  }
}
void BleLink::status(int peer, const std::string& text) { post({What::Notify, peer, Characteristic::SetupStatus, text}); }
void BleLink::nearbyChanged() { post({What::Nearby, connect::kEveryone, {}, {}}); }
bool BleLink::moving() { return replying_ && board_.clock().ms() - lastProgress_ < kStall; }

// ---- On our task ------------------------------------------------------------------

BleLink::Peer* BleLink::peer(int id) {
  for (Peer& p : peers_) if (p.id == id) return &p;
  return nullptr;
}

int64_t BleLink::step() {
  for (;;) {
    Message m;
    {
      platform::Lock hold(*lock_);
      if (inbox_.empty()) break;
      m = std::move(inbox_.front());
      inbox_.pop_front();
    }
    take(m);
  }
  connection_.watch();
  bool moved = false, waiting = false, replying = false, deleting = false;
  for (Peer& p : peers_) {
    if (paused_ && p.reply) end(p, SyncEvent::Stopped), answer(p, ble::error("failed"));   // the app asks again later
    moved |= pump(p);
    if (p.deletion && tryDelete(p, *p.deletion)) p.deletion.reset(), moved = true;
    waiting |= !p.notes.empty() || p.reply;
    replying |= p.reply != nullptr;
    deleting |= p.deletion.has_value();
  }
  replying_ = replying;
  return moved ? 0 : waiting ? 10 : deleting ? 100 : 1000;
}

void BleLink::take(Message& m) {
  Peer* p = peer(m.peer);
  switch (m.what) {
    case What::Connected:
    case What::Paired:
      if (!p && peers_.size() < kMaxPeers) peers_.push_back({}), p = &peers_.back(), p->id = m.peer;
      if (p && m.what == What::Paired && !p->linked) p->linked = true, connection_.linked(m.peer);
      break;
    case What::Gone:
      if (!p) break;
      if (p->reply) end(*p, SyncEvent::Stopped);
      if (p->linked) connection_.unlinked(m.peer);
      std::erase_if(peers_, [&](const Peer& one) { return one.id == m.peer; });
      break;
    case What::Written:
      if (!p || !p->linked) break;                  // the board refuses these already
      if (m.to == Characteristic::Commands) lastRequest_ = board_.clock().ms(), command(*p, m.value);
      if (m.to == Characteristic::SendNetwork) connection_.received(m.peer, m.value);
      // A phone that writes on and on without taking the answers is not served further until it does.
      if (m.to == Characteristic::Extension && p->notes.size() < kInbox) p->notes.push_back({Characteristic::Extension, settings_.apply(m.value)});
      break;
    case What::Notify:
      for (Peer& one : peers_) if (m.peer == connect::kEveryone || one.id == m.peer) one.notes.push_back({m.to, m.value});
      break;
    case What::Nearby:                              // the first part only; the app then reads the whole list
      for (Peer& one : peers_) if (one.linked) one.notes.push_back({Characteristic::NearbyNetworks, connection_.nearby()});
      break;
    case What::Ready:
      if (p && connect::isFinal(connection_.statusFor(m.peer))) p->notes.push_back({Characteristic::SetupStatus, "ready"});
      break;
  }
}

void BleLink::command(Peer& p, std::string_view text) {
  // A new command replaces the reply in progress, without an E for the old one: the app has forgotten it.
  // The same goes for a deletion that still waits: its late E would end the next reply. The app asks again.
  if (p.reply) end(p, SyncEvent::Stopped);
  p.deletion.reset();
  std::erase_if(p.notes, [](const Note& n) { return n.to == Characteristic::Replies; });
  const ble::Command c = ble::parse(text);
  switch (c.verb) {
    case ble::Verb::Bad: answer(p, ble::error("bad command")); break;
    case ble::Verb::Stop: break;                    // the app does not wait for an answer
    case ble::Verb::List: beginList(p); break;
    case ble::Verb::Text: beginText(p, c.number); break;
    case ble::Verb::Get: beginAudio(p, c); break;
    case ble::Verb::Delete:
      p.deletion = Deletion{c, board_.clock().ms() + kDeleteWait};
      break;
  }
}

void BleLink::beginList(Peer& p) {
  auto r = std::make_unique<Reply>();
  for (int tries = 0; tries < 3; tries++) {
    const uint32_t revision = library_.revision(), total = library_.count();
    const CardState card = library_.state();
    bool ok = card == CardState::Ready || card == CardState::ReadOnly;
    r->rows.clear(), r->rows.reserve(total);
    uint32_t bytes = 0;
    std::vector<model::Note> page;
    while (ok && r->rows.size() < total) {
      page.clear();
      ok = library_.list(uint32_t(r->rows.size()), std::min<uint32_t>(50, total - uint32_t(r->rows.size())), page) && !page.empty();
      for (const model::Note& n : page) {
        r->rows.push_back({n.number, n.audioBytes, n.created, n.text == model::TextState::Done});
        bytes += uint32_t(ble::listLine(n.number, n.audioBytes, n.created, r->rows.back().text).size());
      }
    }
    // The app takes a complete list as proof of deletion, so anything but a complete one is an error (X-BLE-6).
    if (ok && library_.state() == card && library_.revision() == revision) {
      r->head = {.kind = "list", .bytes = bytes};
      return begin(p, std::move(r));
    }
    if (!ok) break;
  }
  answer(p, ble::error("failed"));
}

void BleLink::beginText(Peer& p, uint32_t number) {
  model::Note n;
  if (!library_.find(number, n)) return answer(p, ble::error(library_.state() == CardState::Missing ? "failed" : "not found"));
  if (n.text != model::TextState::Done) return answer(p, ble::error("not found"));
  auto r = std::make_unique<Reply>();
  r->reader = library_.read(number, Part::Text);
  if (!r->reader) return answer(p, ble::error("failed"));
  r->head = {.kind = "text", .number = number, .bytes = r->reader->size()};
  begin(p, std::move(r));
}

void BleLink::beginAudio(Peer& p, const ble::Command& c) {
  model::Note n;
  if (!library_.find(c.number, n)) return answer(p, ble::error(library_.state() == CardState::Missing ? "failed" : "not found"));
  const bool compact = n.compact && c.codec != ble::Codec::Pcm;
  if (!n.compact && (c.codec == ble::Codec::Mp3 || (c.codec == ble::Codec::Best && host_.compactComing(c.number)))) {
    if (c.codec == ble::Codec::Mp3) host_.compactComing(c.number);   // asking may start it
    return answer(p, ble::error("not ready"));      // the one error after which today's app goes on
  }
  auto r = std::make_unique<Reply>();
  r->reader = library_.read(c.number, compact ? Part::Compact : Part::Audio);
  if (!r->reader) return answer(p, ble::error("failed"));
  if (c.offset > r->reader->size()) return answer(p, ble::error("bad command"));
  if (c.offset && !r->reader->seek(c.offset)) return answer(p, ble::error("failed"));
  r->head = {.kind = compact ? "mp3" : "pcm", .number = c.number, .bytes = r->reader->size(), .samples = n.samples, .rate = kRate, .start = c.offset};
  r->at = c.offset;
  begin(p, std::move(r));
}

void BleLink::begin(Peer& p, std::unique_ptr<Reply> r) {
  r->progress = lastProgress_ = board_.clock().ms();
  p.reply = std::move(r);
  if (p.reply->head.number) host_.sync(SyncEvent::Started, p.reply->head.number);
}
void BleLink::end(Peer& p, SyncEvent event) {
  const uint32_t number = p.reply->head.number;
  p.reply.reset();                                  // lets go of the file first
  if (number) host_.sync(event, number);
}

bool BleLink::tryDelete(Peer& p, Deletion& d) {
  const uint32_t number = d.command.number;
  Removal result = Removal::Busy;
  model::Note n;
  // Who and when come before in use: a wrong time is `changed` even while the note plays.
  if (!library_.find(number, n)) result = library_.state() == CardState::Missing ? Removal::Failed : Removal::NotFound;
  else if (n.created != d.command.created) result = Removal::Changed;
  else if (!host_.inUse(number, true)) result = library_.remove(number, &d.command.created);
  if (result == Removal::Busy && board_.clock().ms() < d.until) return false;
  switch (result) {
    case Removal::Done: answer(p, ble::done()), host_.sync(SyncEvent::Deleted, number); break;
    case Removal::NotFound: answer(p, ble::error("not found")); break;
    case Removal::Changed: answer(p, ble::error("changed")); break;
    case Removal::Busy: answer(p, ble::error("busy")); break;
    case Removal::Failed: answer(p, ble::error("failed")); break;
  }
  return true;
}

bool BleLink::fill(Reply& r, size_t room) {
  if (!r.started) return r.packet = ble::header(r.head, room), !r.packet.empty();
  if (r.at == r.head.bytes) return r.packet = ble::done(), true;
  r.packet = ble::dataHead(r.at);
  const size_t most = std::min<size_t>(room - ble::kDataHead, r.head.bytes - r.at);
  if (r.reader) {
    r.packet.resize(ble::kDataHead + most);
    const int n = r.reader->read(r.packet.data() + ble::kDataHead, most);
    if (n <= 0) return false;
    r.packet.resize(ble::kDataHead + size_t(n));
  } else {
    while (r.rest.size() < most && r.row < r.rows.size()) {
      const Row& line = r.rows[r.row++];
      r.rest += ble::listLine(line.number, line.bytes, line.created, line.text);
    }
    r.packet += r.rest.substr(0, most);
    r.rest.erase(0, most);
  }
  return true;
}

bool BleLink::pump(Peer& p) {
  platform::Bluetooth& radio = board_.bluetooth();
  const int64_t now = board_.clock().ms();
  const size_t room = size_t(std::clamp(radio.payload(p.id), 20, int(ble::kMaxPacket)));
  bool moved = false;
  while (!p.notes.empty()) {
    const Note& n = p.notes.front();
    if (!p.notesSince) p.notesSince = now;
    std::string_view value = n.value;
    // An address cut in the middle would be a wrong one. The app can read the whole status.
    if (n.to == Characteristic::SetupStatus && value.size() > room) value = value.substr(0, value.find(' '));
    const bool sent = radio.notify(p.id, n.to, value.substr(0, room));
    if (!sent && now - p.notesSince < kStall) return moved;
    p.notes.pop_front(), p.notesSince = 0, moved = true;   // or nobody listens: such news grow old
  }
  for (int i = 0; i < kBurst && p.reply; i++) {
    Reply& r = *p.reply;
    if (r.packet.empty() && !fill(r, room)) {
      answer(p, ble::error("failed"));
      end(p, SyncEvent::Stopped);
      return true;
    }
    if (!radio.notify(p.id, Characteristic::Replies, r.packet)) {
      if (now - r.progress >= kStall) end(p, SyncEvent::Stopped);
      return moved;
    }
    moved = true, r.progress = lastProgress_ = now;
    if (r.packet[0] == 'E') return end(p, SyncEvent::Delivered), true;
    if (r.packet[0] == 'D') r.at += uint32_t(r.packet.size() - ble::kDataHead);
    r.started = true;
    r.packet.clear();
  }
  return moved;
}

}  // namespace services
