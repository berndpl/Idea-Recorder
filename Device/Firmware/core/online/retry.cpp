#include "core/online/retry.h"

#include "core/text/text.h"

#include <algorithm>

namespace online {

using model::Note;
using model::TextState;

bool foreign(std::string_view language) { return !language.empty() && language != "de" && language != "en" && language != "und"; }

bool wantsTranslation(const Note& n) {
  if (n.translation != model::Translation::None) return n.translation == model::Translation::Text;
  if (!n.language.empty()) return foreign(n.language);
  int other = 0, latin = 0;
  for (size_t at = 0; at < n.preview.size();) {
    const uint32_t c = text::next(n.preview, at);
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= 0xC0 && c < 0x250)) latin++;
    else if ((c >= 0x370 && c < 0x2000) || (c >= 0x3040 && c < 0xE000)) other += c >= 0x3040 ? 3 : 1;   // such a sign is worth a few letters
  }
  return other > latin;                                // a foreign name in a German note is no reason
}

Need needOf(const Note& n) {
  switch (n.text) {
    case TextState::NoSpeech: case TextState::Failed: return Need::Nothing;
    case TextState::Done: return (n.insights && n.formatted && !wantsTranslation(n)) || n.attempts == kGivenUp ? Need::Nothing : Need::Extras;
    default: return Need::Transcript;  // Running, too: a restart interrupted it
  }
}

int64_t delayAfter(int attempts) {
  if (attempts <= 0) return 0;
  return 60 * (attempts >= 5 ? 30 : int64_t(1) << attempts);
}

bool due(const Note& n, int64_t utc) {
  // A time further ahead than any delay was written with a wrong clock.
  return n.retryAt <= utc || n.retryAt > utc + delayAfter(5);
}

void failed(Note& n, int64_t utc) {
  if (n.attempts < kGivenUp - 1) n.attempts++;
  n.retryAt = utc + delayAfter(n.attempts);
}

bool release(Note& n) {
  if (!n.retryAt || needOf(n) == Need::Nothing) return false;
  n.retryAt = 0;
  return true;
}

bool Choice::offer(const Note& n) {
  const Need need = needOf(n);
  if (need == Need::Nothing) return false;
  if (!due(n, utc_)) {
    next_ = next_ ? std::min(next_, n.retryAt) : n.retryAt;
    return false;
  }
  if (need == Need::Transcript) return note_ = n, found_ = true;
  if (!found_) note_ = n, found_ = true;  // goes last: keep it, but look for a waiting recording
  return false;
}

void Pacer::wake(int64_t ms) {
  *this = {};
  lastStart_ = ms - kIntervalMs;
}

bool Pacer::may(int64_t ms, int64_t idleMs, bool urgent, bool joined) const {
  if (ms < pauseUntil_ && !joined) return false;
  if (urgent) return true;
  return used(ms) < kBudgetMs && idleMs >= kIdleMs && ms >= lastStart_ + kIntervalMs;
}

int64_t Pacer::waitMs(int64_t ms, int64_t idleMs, bool joined) const {
  if (used(ms) >= kBudgetMs) return -1;
  int64_t wait = joined ? 0 : pauseUntil_ - ms;
  wait = std::max({wait, kIdleMs - idleMs, lastStart_ + kIntervalMs - ms});
  return std::max<int64_t>(wait, 0);
}

void Pacer::started(int64_t ms) { startedAt_ = lastStart_ = ms; }

void Pacer::ended(int64_t ms) {
  if (startedAt_ >= 0) used_ += ms - startedAt_;
  startedAt_ = -1;
}

void Pacer::noNetwork(int64_t ms) { pauseUntil_ = ms + kNoNetworkMs; }

int64_t Pacer::allowance(int64_t ms, int parts, bool urgent) const {
  const int64_t own = kBudgetMs + int64_t(std::max(parts - 1, 0)) * kPerPartMs;
  // Several parts may take their own time; one short note only gets what is left of the period.
  return urgent || parts > 1 ? own : std::max<int64_t>(kBudgetMs - used(ms), 0);
}

}  // namespace online
