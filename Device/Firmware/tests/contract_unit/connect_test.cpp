// AC-CON-1: every order of events, not a sample. The machine is a pure function, so its reachable states can be walked
// completely; a rule that holds for every step from every reachable state holds for every order of events.
#include <deque>
#include <map>
#include <random>
#include <set>

#include "core/connect/connect.h"
#include "tests/check.h"

using namespace connect;
using Kind = Event::Kind;

namespace {
struct Node { Machine machine; uint32_t next = 1; };

// Everything that can happen next: early, late, twice, with a stale number, from either of two phones.
std::vector<Event> events(const Node& n) {
  std::vector<Event> all{{.kind = Kind::Open}, {.kind = Kind::Leave}, {.kind = Kind::WifiUp, .name = "Old", .address = "10.0.0.9"}, {.kind = Kind::WifiDown}};
  for (int peer : {1, 2}) {
    all.push_back({.kind = Kind::Linked, .peer = peer}), all.push_back({.kind = Kind::Unlinked, .peer = peer});
    for (Trouble t : {Trouble::None, Trouble::Invalid, Trouble::Full})
      all.push_back({.kind = Kind::Received, .peer = peer, .id = n.next, .wanted = {"Net", "password"}, .trouble = t});
  }
  for (uint32_t id : {n.machine.active().value_or(9999999), 0u}) {
    for (Trouble t : {Trouble::None, Trouble::Password, Trouble::NotFound, Trouble::NoAnswer})
      all.push_back({.kind = Kind::Joined, .id = id, .trouble = t, .address = "10.0.0.7"});
    for (Trouble t : {Trouble::None, Trouble::Storage}) all.push_back({.kind = Kind::Stored, .id = id, .trouble = t});
    all.push_back({.kind = Kind::Timeout, .id = id});
  }
  return all;
}
bool ends(const std::string& s) { return isFinal(s) || s == "closed"; }

// One step with every rule that must hold for it. Returns the first broken one, or null.
const char* step(Node& n, const Event& e) {
  const Machine before = n.machine;
  const auto actions = n.machine.on(e);
  int finals = 0, joins = 0, cancels = 0, stores = 0;
  for (const Action& a : actions) {
    finals += a.kind == Action::Kind::Status && ends(a.text);
    joins += a.kind == Action::Kind::Join, cancels += a.kind == Action::Kind::Cancel, stores += a.kind == Action::Kind::Store;
  }
  const auto was = before.active(), is = n.machine.active();
  if (e.kind == Kind::Received) {
    n.next++;
    if (is == std::optional(e.id)) { if (finals) return "a final status although the attempt has just begun"; }
    else if (finals != 1) return "a network that is not tried needs exactly one final status";
    if (was && is != was) return "a second network disturbed the first";
    for (const Action& a : actions)
      if (was && (a.kind != Action::Kind::Status || a.peer != e.peer)) return "the refusal reached somebody else";
  } else if (was) {
    if (finals != (is ? 0 : 1)) return "an attempt must end with exactly one final status";
  } else if (finals && e.kind != Kind::Leave) return "a final status without an attempt";
  if (was && joins) return "two joins at once";
  if (was && !is && e.kind == Kind::Leave && !cancels) return "leaving did not cancel the join";
  if (stores && !(e.kind == Kind::Received && before.online()) && !(e.kind == Kind::Joined && e.trouble == Trouble::None)) return "stored before it worked";
  if (!n.machine.open() && (is || n.machine.statusFor(1) != "closed")) return "still at work after leaving";
  if (e.kind == Kind::Open && !n.machine.open()) return "Connect did not open at once";
  return nullptr;
}
}  // namespace

TEST(AC_CON_1_every_order_of_events) {
  std::map<std::string, std::set<std::string>> reach;               // state -> states one event away
  std::map<std::string, Screen> screens;
  std::set<std::pair<int, int>> pairs;                              // screens one event apart, while Connect is open
  std::deque<Node> open{Node{}};
  std::set<std::string> seen{Machine().key()};
  size_t steps = 0;
  while (!open.empty()) {
    const Node from = open.front();
    open.pop_front();
    for (const Event& e : events(from)) {
      Node to = from;
      steps++;
      if (const char* wrong = step(to, e)) { std::printf("  from %s, event %d: %s\n", from.machine.key().c_str(), int(e.kind), wrong); CHECK(false); return; }
      const std::string key = to.machine.key();
      if (from.machine.open() && to.machine.open()) {
        reach[from.machine.key()].insert(key);
        screens[key] = to.machine.screen(), screens[from.machine.key()] = from.machine.screen();
        if (from.machine.screen() != to.machine.screen()) pairs.insert({int(from.machine.screen()), int(to.machine.screen())});
      }
      if (seen.insert(key).second) open.push_back(to);
    }
  }
  std::printf("  Connect: %zu states, %zu steps, screen changes:", seen.size(), steps);
  static const char* const names[] = {"Waiting", "Paired", "Joining", "Connected", "Problem"};
  for (const auto& [a, b] : pairs) std::printf(" %s>%s", names[a], names[b]);
  std::printf("\n");
  // Each screen can be reached from each other one without closing Connect, in one or more events.
  for (const auto& [start, screen] : screens) {
    std::set<std::string> found{start};
    std::deque<std::string> todo{start};
    while (!todo.empty()) {
      const std::string s = todo.front();
      todo.pop_front();
      for (const std::string& t : reach[s]) if (found.insert(t).second) todo.push_back(t);
    }
    std::set<Screen> got;
    for (const std::string& s : found) got.insert(screens[s]);
    CHECK_EQ(got.size(), size_t(5));
    if (got.size() != 5) return;
  }
  CHECK(seen.size() > 50);
}

TEST(AC_CON_1_long_random_orders) {
  std::mt19937 random(7);
  for (int run = 0; run < 200; run++) {
    Node n;
    for (int i = 0; i < 300; i++) {
      const auto all = events(n);
      const char* wrong = step(n, all[random() % all.size()]);
      if (wrong) std::printf("  %s\n", wrong);
      CHECK(!wrong);
    }
  }
}

TEST(AC_CON_6_opens_in_the_true_state) {
  Machine m;
  m.on({.kind = Kind::Linked, .peer = 1});
  m.on({.kind = Kind::WifiUp, .name = "Home", .address = "10.0.0.2"});
  m.on({.kind = Kind::Open});
  CHECK(m.screen() == Screen::Connected && m.appLinked() && m.name() == "Home");
  m.on({.kind = Kind::WifiDown});
  CHECK(m.screen() == Screen::Paired);
  m.on({.kind = Kind::Unlinked, .peer = 1});
  CHECK(m.screen() == Screen::Waiting);
}
