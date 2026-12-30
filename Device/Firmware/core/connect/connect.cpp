#include "core/connect/connect.h"

#include <algorithm>

namespace connect {

bool isFinal(const std::string& s) {
  const std::string word = s.substr(0, s.find(' '));
  return word == "joined" || word == "saved" || word == "failed" || word == "invalid";
}

Screen Machine::screen() const {
  if (active_ && !active_->storing) return Screen::Joining;
  if (trouble_ != Trouble::None) return Screen::Problem;
  if (online_) return Screen::Connected;
  return linked_.empty() ? Screen::Waiting : Screen::Paired;
}

void Machine::finish(std::vector<Action>& out, std::string text) {
  status_ = std::move(text);
  owner_ = active_->peer;
  out.push_back({.kind = Action::Kind::Status, .peer = owner_, .text = status_});
  active_.reset();
}
void Machine::fail(std::vector<Action>& out, Trouble t) {
  trouble_ = t;
  failed_ = active_->wanted.name;
  finish(out, "failed");
}

std::vector<Action> Machine::on(const Event& e) {
  using Kind = Event::Kind;
  std::vector<Action> out;
  const bool mine = active_ && active_->id == e.id;
  switch (e.kind) {
    case Kind::Open:
      if (open_) break;
      open_ = true, trouble_ = Trouble::None, status_ = "ready", owner_ = kEveryone;
      out.push_back({.kind = Action::Kind::Pairing, .on = true});
      out.push_back({.kind = Action::Kind::Status, .text = status_});
      break;
    case Kind::Leave:
      if (!open_) break;
      out.push_back({.kind = Action::Kind::Pairing});
      if (active_) out.push_back({.kind = Action::Kind::Cancel, .id = active_->id});
      open_ = false, active_.reset(), trouble_ = Trouble::None, status_ = "closed", owner_ = kEveryone;
      out.push_back({.kind = Action::Kind::Status, .text = status_});   // also the final status of a join
      break;
    case Kind::Linked:
      if (std::find(linked_.begin(), linked_.end(), e.peer) == linked_.end()) linked_.push_back(e.peer);
      break;
    case Kind::Unlinked:
      std::erase(linked_, e.peer);
      if (active_ && active_->peer == e.peer) active_->peer = kEveryone;
      if (owner_ == e.peer) owner_ = kEveryone;
      break;
    case Kind::Received: {
      const auto answer = [&](const char* text) { out.push_back({.kind = Action::Kind::Status, .peer = e.peer, .text = text}); };
      if (!open_) { answer("closed"); break; }
      if (active_) { answer("invalid"); break; }            // never mixed with the first
      trouble_ = e.trouble;
      active_ = Active{e.wanted, e.id, e.peer, online_, false};
      if (e.trouble != Trouble::None) {
        failed_ = e.wanted.name;
        finish(out, "invalid");
      } else if (online_) {
        out.push_back({.kind = Action::Kind::Store, .id = e.id, .wanted = e.wanted});
      } else {
        status_ = "joining", owner_ = e.peer;
        out.push_back({.kind = Action::Kind::Status, .peer = e.peer, .text = status_});
        out.push_back({.kind = Action::Kind::Join, .id = e.id, .wanted = e.wanted});
      }
      break;
    }
    case Kind::Joined:
      if (!mine || active_->storing) break;                 // cancelled or timed out before
      if (e.trouble != Trouble::None) { online_ = false; fail(out, e.trouble); break; }
      online_ = true, name_ = active_->wanted.name, address_ = e.address;
      active_->storing = active_->joined = true;
      out.push_back({.kind = Action::Kind::Store, .id = e.id, .wanted = active_->wanted, .on = true});
      break;
    case Kind::Stored:
      if (!mine || !active_->storing) break;
      if (e.trouble != Trouble::None) fail(out, e.trouble);
      else finish(out, std::string(active_->joined ? "joined" : "saved") + (address_.empty() ? "" : " " + address_));
      break;
    case Kind::Timeout:
      if (!mine || active_->storing) break;
      out.push_back({.kind = Action::Kind::Cancel, .id = e.id});
      online_ = false;
      fail(out, Trouble::NoAnswer);
      break;
    case Kind::WifiUp:
      online_ = true, name_ = e.name, address_ = e.address;
      if (!active_) trouble_ = Trouble::None;
      break;
    case Kind::WifiDown:
      online_ = false;
      if (open_ && !active_ && (status_.starts_with("joined") || status_.starts_with("saved"))) {
        status_ = "ready", owner_ = kEveryone;
        out.push_back({.kind = Action::Kind::Status, .text = status_});
      }
      break;
  }
  return out;
}

std::string Machine::key() const {
  std::string k = std::to_string(open_) + std::to_string(online_) + std::to_string(int(trouble_)) + status_ + "/" + std::to_string(owner_);
  if (active_) k += " a" + std::to_string(active_->peer) + std::to_string(active_->storing) + std::to_string(active_->joined);
  std::vector<int> sorted = linked_;
  std::sort(sorted.begin(), sorted.end());
  for (int p : sorted) k += " " + std::to_string(p);
  return k;
}

}  // namespace connect
