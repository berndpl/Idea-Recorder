// How Connect behaves (spec 6.13), as a pure function of events. It never does anything itself: each event
// returns the actions to carry out, in order. services/connection.cpp carries them out.
//
// The rule that shapes it (REQ-CON-3): every network received gets exactly one final status:
// joined, saved, failed, invalid or closed. While one is being tried, another is answered `invalid` at once, to its
// sender only, because today's app takes any `invalid` it hears as the end of its own attempt (REQ-CON-9).
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace connect {

enum class Screen : uint8_t { Waiting, Paired, Joining, Connected, Problem };
enum class Trouble : uint8_t { None, Password, NotFound, NoAnswer, Invalid, Full, Storage };
constexpr int kEveryone = -1;

struct Wanted { std::string name, password; };

struct Event {
  enum class Kind : uint8_t {
    Open,        // the user opened Connect
    Leave,       // left it, or the device goes to sleep
    Linked,      // peer: paired and encrypted
    Unlinked,    // peer
    Received,    // peer, id, wanted, trouble (None, Invalid or Full: the caller checked it against the saved ones)
    Joined,      // id, trouble (None: on Wi-Fi with name and address)
    Stored,      // id, trouble (None or Storage)
    WifiUp,      // name, address: joined by itself
    WifiDown,
    Timeout,     // id: the radio never answered
  };
  Kind kind;
  int peer = kEveryone;
  uint32_t id = 0;
  Wanted wanted = {};
  Trouble trouble = Trouble::None;
  std::string name = {}, address = {};
};

struct Action {
  enum class Kind : uint8_t {
    Status,      // tell peer (or everyone linked) text
    Join,        // id, wanted; ends in Joined or Timeout
    Cancel,      // stop joining; nothing more is expected
    Store,       // id, wanted, used: ends in Stored
    Pairing,     // allow new pairings, or not
  };
  Kind kind;
  int peer = kEveryone;
  uint32_t id = 0;
  std::string text = {};
  Wanted wanted = {};
  bool on = false;               // Pairing: allowed. Store: it is the network in use now.
};

// What peers read, small enough to be copied after each event for readers that must not wait.
struct Status {
  bool open = false;
  int owner = kEveryone;
  std::string text = "closed";
  // The result of an attempt belongs to its sender, or to everyone once the sender is gone, because it may come
  // back under a new number (REQ-CON-6).
  std::string forPeer(int peer) const { return open && owner != kEveryone && owner != peer ? "ready" : text; }
};

class Machine {
 public:
  std::vector<Action> on(const Event& e);

  bool open() const { return open_; }
  Screen screen() const;
  Trouble trouble() const { return trouble_; }
  bool appLinked() const { return !linked_.empty(); }
  bool online() const { return online_; }
  // The network being tried, the one in use, or the one that failed.
  const std::string& name() const { return active_ ? active_->wanted.name : trouble_ != Trouble::None ? failed_ : name_; }
  std::optional<uint32_t> active() const { return active_ ? std::optional(active_->id) : std::nullopt; }
  Status status() const { return {open_, owner_, status_}; }
  std::string statusFor(int peer) const { return status().forPeer(peer); }
  // Every part that decides what happens next, without ids: for exhaustive tests.
  std::string key() const;

 private:
  struct Active { Wanted wanted; uint32_t id; int peer; bool storing, joined; };
  void finish(std::vector<Action>& out, std::string text);
  void fail(std::vector<Action>& out, Trouble t);

  bool open_ = false, online_ = false;
  std::vector<int> linked_;
  std::optional<Active> active_;
  Trouble trouble_ = Trouble::None;
  std::string name_, address_, failed_, status_ = "closed";
  int owner_ = kEveryone;
};

bool isFinal(const std::string& status);

}  // namespace connect
