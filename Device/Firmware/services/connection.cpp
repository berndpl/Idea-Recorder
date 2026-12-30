#include "services/connection.h"

#include <algorithm>

#include "core/text/utf8.h"

namespace services {

using connect::Event;
using connect::Trouble;

namespace {
constexpr const char* kStore = "networks";
constexpr int64_t kMinute = 60 * 1000;
constexpr int64_t kPause = 5 * kMinute;             // REQ-NET-4
constexpr int64_t kDay = 24 * 60 * kMinute;
constexpr int64_t kAnswer = 45 * 1000;              // longest wait for the radio; the app gives up after 75 s
constexpr size_t kNearbyBytes = 500;

Trouble trouble(platform::Join j) {
  switch (j) {
    case platform::Join::Ok: return Trouble::None;
    case platform::Join::Refused: return Trouble::Password;
    case platform::Join::NotFound: return Trouble::NotFound;
    default: return Trouble::NoAnswer;
  }
}
}  // namespace

Connection::Connection(platform::Board& board, DeviceSettings& settings, SyncHost& host, int port)
    : board_(board), settings_(settings), host_(host), port_(port), serving_(board.tasks().mutex()),
      lock_(board.tasks().mutex()), quick_(board.tasks().mutex()), wake_(board.tasks().signal()) {
  std::string stored;
  if (board.store().get(kStore, stored)) networks_ = model::Networks::unpack(stored);
}

void Connection::start(size_t stackBytes) {
  board_.tasks().start("wifi", platform::Priority::Low, stackBytes, [this] { for (;;) wake_->wait(step()); });
}

// ---- Connect ----------------------------------------------------------------

void Connection::happen(Event first) {
  {
    platform::Lock hold(*lock_);
    std::vector<Event> events{std::move(first)};
    for (size_t i = 0; i < events.size(); i++) {
      auto actions = machine_.on(events[i]);
      { platform::Lock copy(*quick_); status_ = machine_.status(); }
      for (connect::Action& a : actions) {
        switch (a.kind) {
          case connect::Action::Kind::Status:
            if (hooks_.status) hooks_.status(a.peer, a.text);
            break;
          case connect::Action::Kind::Pairing: board_.bluetooth().allowPairing(a.on); break;
          case connect::Action::Kind::Join:
            a.wanted.password = networks_.passwordFor(a.wanted.name, a.wanted.password);   // REQ-SET-4
            pending_ = Pending{a.id, std::move(a.wanted)};
            deadline_ = board_.clock().ms() + kAnswer;
            if (autoJoin_) board_.wifi().cancel();   // the user's network comes first
            break;
          case connect::Action::Kind::Cancel:
            pending_.reset();
            if (joiningId_ == a.id) board_.wifi().cancel();
            break;
          case connect::Action::Kind::Store: {
            model::Networks next = networks_;
            const bool ok = next.put(a.wanted.name, a.wanted.password, a.on) && keep(next);
            events.push_back({.kind = Event::Kind::Stored, .id = a.id, .trouble = ok ? Trouble::None : Trouble::Storage});
            break;
          }
        }
      }
    }
  }
  wake_->set();
  changed();
}

bool Connection::keep(const model::Networks& next) {
  if (next.all() == networks_.all()) return true;
  if (!board_.store().set(kStore, next.pack())) return false;
  networks_ = next;
  return true;
}

void Connection::open() {
  {
    platform::Lock hold(*lock_);
    if (!machine_.open()) nextLook_ = nextJoin_ = 0;
    lastSetup_ = board_.clock().ms();
  }
  happen({.kind = Event::Kind::Open});
}
void Connection::leave() {
  happen({.kind = Event::Kind::Leave});
}
void Connection::touched() { platform::Lock hold(*lock_); lastSetup_ = board_.clock().ms(); }
void Connection::linked(int peer) { touched(); happen({.kind = Event::Kind::Linked, .peer = peer}); }
void Connection::unlinked(int peer) { happen({.kind = Event::Kind::Unlinked, .peer = peer}); }

void Connection::received(int peer, std::string_view text) {
  const size_t end = text.find('\n');
  Event e{.kind = Event::Kind::Received, .peer = peer};
  e.wanted.name = text.substr(0, end);
  if (end != std::string_view::npos) e.wanted.password = text.substr(end + 1);
  {
    platform::Lock hold(*lock_);
    e.id = ++lastId_;
    lastSetup_ = board_.clock().ms();
    const auto check = networks_.check(e.wanted.name, e.wanted.password);
    e.trouble = end == std::string_view::npos || check == model::NetworkCheck::Invalid ? Trouble::Invalid
                : check == model::NetworkCheck::Full                                   ? Trouble::Full : Trouble::None;
    if (e.trouble == Trouble::Invalid && !text::plainLine(e.wanted.name)) e.wanted.name.clear();   // not fit to be shown
  }
  happen(std::move(e));
}
std::string Connection::statusFor(int peer) { platform::Lock copy(*quick_); return status_.forPeer(peer); }
std::string Connection::nearby() { platform::Lock copy(*quick_); return nearby_; }
int64_t Connection::lastSetupMs() { platform::Lock hold(*lock_); return lastSetup_; }
bool Connection::settingUp() { platform::Lock hold(*lock_); return machine_.active().has_value(); }

void Connection::watch() {
  uint32_t id = 0;
  {
    platform::Lock hold(*lock_);
    if (const auto active = machine_.active(); active && board_.clock().ms() >= deadline_) id = *active;
  }
  if (id) happen({.kind = Event::Kind::Timeout, .id = id});
}

// ---- Settings ---------------------------------------------------------------

void Connection::setSync(bool on) {
  { platform::Lock hold(*lock_); sync_ = on; nextAnnounce_ = 0; }
  if (!on) serveOrHush();                            // off means now, not after the radio's next step
  wake_->set(), changed();
}
void Connection::setLowBattery(bool low) { { platform::Lock hold(*lock_); low_ = low; } wake_->set(); }
void Connection::tryNow() { { platform::Lock hold(*lock_); nextJoin_ = 0; } wake_->set(); }
void Connection::sleep() {
  leave();
  {
    platform::Lock hold(*lock_);
    asleep_ = true;
    if (autoJoin_) board_.wifi().cancel();
  }
  serveOrHush();
  wake_->set();
}
void Connection::forget() {
  leave();
  {
    platform::Lock hold(*lock_);
    networks_ = {};
    { platform::Lock copy(*quick_); nearby_.clear(); }
    board_.store().remove(kStore);
    if (autoJoin_) board_.wifi().cancel();
  }
  wake_->set(), changed();
}

NetworkChange Connection::save(std::string_view name, std::string_view password) {
  NetworkChange result = NetworkChange::Ok;
  {
    platform::Lock hold(*lock_);
    const auto check = networks_.check(name, password);
    if (check != model::NetworkCheck::Ok) return check == model::NetworkCheck::Full ? NetworkChange::Full : NetworkChange::Invalid;
    model::Networks next = networks_;
    next.put(name, password, false);
    if (!keep(next)) result = NetworkChange::Failed;
  }
  changed();
  return result;
}
NetworkChange Connection::remove(std::string_view name) {
  {
    platform::Lock hold(*lock_);
    model::Networks next = networks_;
    if (!next.remove(name)) return NetworkChange::Unknown;
    if (next.all().empty()) return NetworkChange::Last;
    if (!keep(next)) return NetworkChange::Failed;
  }
  changed();
  return NetworkChange::Ok;
}
std::vector<std::string> Connection::saved() {
  platform::Lock hold(*lock_);
  std::vector<std::string> names;
  for (const auto& n : networks_.all()) names.push_back(n.name);
  return names;
}

ConnectionState Connection::state() {
  platform::Lock hold(*lock_);
  ConnectionState s;
  s.open = machine_.open(), s.screen = machine_.screen(), s.trouble = machine_.trouble(), s.name = machine_.name();
  s.appLinked = machine_.appLinked();
  s.up = up_;
  if (up_) s.network = link_.name, s.address = link_.address, s.rssi = link_.rssi;
  s.joining = autoJoin_, s.lastJoin = lastJoin_, s.saved = networks_.all().size(), s.announced = announced_;
  return s;
}

// ---- The radio, only from its own task ----------------------------------------

int64_t Connection::step() {
  const int64_t now = board_.clock().ms();
  const platform::Link link = board_.wifi().link();
  std::optional<Pending> wanted;
  bool lost, renamed, off, looking, joining, time;
  {
    platform::Lock hold(*lock_);
    lost = up_ && !link.up;
    renamed = up_ && link.up && (link.address != link_.address || link.name != link_.name);
    if (lost) up_ = false, nextJoin_ = 0;
    if (up_) link_ = link;
    std::swap(wanted, pending_);
    if (wanted) joiningId_ = wanted->id;
    const bool open = machine_.open();
    off = asleep_ || (!open && (low_ || networks_.all().empty()));
    looking = open && now >= nextLook_ && !machine_.active();
    // After a failed attempt in Connect the reason has to stay on the screen, so nothing else is tried there.
    joining = !up_ && !low_ && !networks_.all().empty() && now >= nextJoin_ && !(open && machine_.trouble() != Trouble::None);
    time = up_ && now >= nextTime_;
  }
  if (lost) happen({.kind = Event::Kind::WifiDown});
  if (renamed) happen({.kind = Event::Kind::WifiUp, .name = link.name, .address = link.address});
  serveOrHush();
  if (wanted) return joinWanted(*wanted), 0;
  if (off) return radioOff(), 60 * 1000;
  if (looking) return look(), 0;
  if (joining) return joinSaved(), 0;
  if (time) return readTime(), 0;
  return 500;
}

void Connection::radioOff() {
  bool was;
  {
    platform::Lock hold(*lock_);
    if (!radio_) return;
    radio_ = false;
    was = up_, up_ = false;
  }
  if (was) happen({.kind = Event::Kind::WifiDown});
  serveOrHush();
  board_.wifi().leave();
}

platform::Join Connection::join(const std::string& name, const std::string& password, uint32_t id) {
  {
    platform::Lock hold(*lock_);
    joiningId_ = id, autoJoin_ = id == 0, radio_ = true;
    board_.wifi().expect();
    // Something came in between the decision and now.
    const bool stale = id ? machine_.active() != std::optional(id) : pending_ || asleep_;
    if (stale) { joiningId_ = 0, autoJoin_ = false; return platform::Join::Cancelled; }
  }
  const platform::Join result = board_.wifi().join(name, password);
  platform::Lock hold(*lock_);
  joiningId_ = 0, autoJoin_ = false;
  if (result == platform::Join::Ok) link_ = board_.wifi().link(), up_ = link_.up;
  return result == platform::Join::Ok && !up_ ? platform::Join::NoAnswer : result;    // lost again at once
}

void Connection::joinWanted(const Pending& p) {
  const platform::Join result = join(p.wanted.name, p.wanted.password, p.id);
  std::string address;
  bool cancelled;
  {
    platform::Lock hold(*lock_);
    address = link_.address;
    cancelled = machine_.active() != std::optional(p.id);
    if (cancelled || result != platform::Join::Ok) up_ = false;
    if (cancelled) nextJoin_ = 0;                    // back to the saved ones
    else if (result == platform::Join::Ok) nextTime_ = 0, lastJoin_ = Trouble::None;
  }
  if (cancelled) return board_.wifi().leave();       // the user left: this network was never saved
  happen({.kind = Event::Kind::Joined, .id = p.id, .trouble = trouble(result), .name = p.wanted.name, .address = address});
  serveOrHush();
}

// The one used last, then the strongest other one in range (REQ-NET-2). Together they are one attempt.
void Connection::joinSaved() {
  std::vector<model::SavedNetwork> list;
  { platform::Lock hold(*lock_); list = networks_.all(); }
  if (list.empty()) return;
  std::string name = list[0].name;
  platform::Join result = join(name, list[0].password, 0);
  if (result != platform::Join::Ok && result != platform::Join::Cancelled && list.size() > 1) {
    auto found = board_.wifi().scan();
    showNearby(found);
    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.rssi > b.rssi; });
    for (const platform::Network& n : found) {
      const auto known = std::find_if(list.begin() + 1, list.end(), [&](const auto& s) { return s.name == n.name; });
      if (known == list.end()) continue;
      name = known->name;
      result = join(name, known->password, 0);
      break;
    }
  }
  const bool ok = result == platform::Join::Ok;
  bool keepRadio;
  std::string address;
  {
    platform::Lock hold(*lock_);
    keepRadio = ok || machine_.open() || pending_;
    if (ok) {
      model::Networks next = networks_;
      next.used(name);
      keep(next);                                    // if it fails, only the order is lost
      lastJoin_ = Trouble::None, nextTime_ = 0, address = link_.address;
    } else if (result != platform::Join::Cancelled) {
      lastJoin_ = trouble(result), nextJoin_ = board_.clock().ms() + kPause;
    }
  }
  if (ok) happen({.kind = Event::Kind::WifiUp, .name = name, .address = address});
  else if (!keepRadio) radioOff();
  serveOrHush();
  changed();
}

void Connection::look() {
  { platform::Lock hold(*lock_); radio_ = true; }
  auto found = board_.wifi().scan();
  {
    platform::Lock hold(*lock_);
    // While online one look is enough: each one interrupts a running sync.
    nextLook_ = up_ ? INT64_MAX : board_.clock().ms() + (found.empty() ? 5000 : 30000);
  }
  showNearby(std::move(found));
}

void Connection::showNearby(std::vector<platform::Network> found) {
  std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.rssi > b.rssi; });
  std::string text;
  std::vector<std::string> seen;
  for (const platform::Network& n : found) {
    if (!model::validNetworkName(n.name) || std::find(seen.begin(), seen.end(), n.name) != seen.end()) continue;
    if (text.size() + n.name.size() + 1 > kNearbyBytes) break;
    text += (text.empty() ? "" : "\n") + n.name;
    seen.push_back(n.name);
  }
  {
    platform::Lock copy(*quick_);
    if (text == nearby_ || (text.empty() && !nearby_.empty())) return;   // an empty scan is more often an error than the truth
    nearby_ = text;
  }
  if (hooks_.nearby) hooks_.nearby();
}

void Connection::readTime() {
  int64_t utc = 0, now = 0;
  const int64_t last = settings_.lastNetworkTime();
  const bool known = last && board_.clock().utc(now) && now >= last && now - last < kDay / 1000;
  const bool ok = known || board_.wifi().networkTime(utc);
  if (ok && !known) settings_.networkTime(utc);
  platform::Lock hold(*lock_);
  nextTime_ = board_.clock().ms() + (known ? kDay - (now - last) * 1000 : ok ? kDay : kMinute);
}

void Connection::serveOrHush() {
  platform::Lock one(*serving_);
  bool want, was, announce;
  {
    platform::Lock hold(*lock_);
    want = up_ && sync_ && !asleep_, was = served_;
    served_ = want;
    announce = want && !announced_ && board_.clock().ms() >= nextAnnounce_;
  }
  if (want != was && hooks_.serve) hooks_.serve(want);
  if (!want && was) board_.net().hush();
  const bool ok = announce && board_.net().announce(host_.name(), port_);
  platform::Lock hold(*lock_);
  if (!want) announced_ = false, nextAnnounce_ = 0;
  if (ok) announced_ = true;
  else if (announce) nextAnnounce_ = board_.clock().ms() + 10000;
}

}  // namespace services
