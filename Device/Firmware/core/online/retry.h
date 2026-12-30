// When to work on which note (spec 4.7). Pure decisions: the caller gives the time and the rows.
#pragma once
#include <cstdint>
#include <string_view>

#include "core/model/note.h"

namespace online {

constexpr int64_t kIdleMs = 8'000, kIntervalMs = 60'000, kNoNetworkMs = 5 * 60'000;
constexpr int64_t kBudgetMs = 3 * 60'000, kPerPartMs = 90'000;
constexpr uint8_t kGivenUp = 255;  // Note::attempts of a note whose insights must not be tried again

enum class Need : uint8_t { Nothing, Transcript, Extras };
Need needOf(const model::Note& n);

// Which notes are translated: those in neither of the two languages of the interface.
bool foreign(std::string_view language);
// Also true for a note from before there were translations whose characters show that it is needed (Kana, Kanji, Hangul,
// Cyrillic, Greek and others). One in Latin letters cannot be told apart cheaply and stays as it is.
bool wantsTranslation(const model::Note& n);

// Seconds to wait after the given number of failures in a row: 2, 4, 8, 16, then 30 minutes.
int64_t delayAfter(int attempts);
bool due(const model::Note& n, int64_t utc);
void failed(model::Note& n, int64_t utc);   // counts the failure and sets the next time
bool release(model::Note& n);               // after a success elsewhere; true if the row changed

// Rows come newest first. The first call that returns true ends the search.
class Choice {
 public:
  explicit Choice(int64_t utc) : utc_(utc) {}
  bool offer(const model::Note& n);
  bool found() const { return found_; }
  const model::Note& note() const { return note_; }
  // The earliest time at which a delayed note becomes due, or 0.
  int64_t next() const { return next_; }
 private:
  int64_t utc_, next_ = 0;
  bool found_ = false;
  model::Note note_;
};

// The rules about time, for one waking period.
class Pacer {
 public:
  void wake(int64_t ms);
  // Note work may start now. `urgent`: just recorded, or chosen with Transcribe.
  bool may(int64_t ms, int64_t idleMs, bool urgent, bool joined) const;
  int64_t waitMs(int64_t ms, int64_t idleMs, bool joined) const;  // until an ordinary note may start; -1: not before the next wake
  void started(int64_t ms);
  void ended(int64_t ms);
  void noNetwork(int64_t ms);
  void clearPause() { pauseUntil_ = 0; }
  // How long one note may take: what is left of the period, and more for a long recording.
  int64_t allowance(int64_t ms, int parts, bool urgent) const;
 private:
  int64_t used(int64_t ms) const { return used_ + (startedAt_ >= 0 ? ms - startedAt_ : 0); }
  int64_t used_ = 0, startedAt_ = -1, lastStart_ = -kIntervalMs, pauseUntil_ = 0;
};

}  // namespace online
