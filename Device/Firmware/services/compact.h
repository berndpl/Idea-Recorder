// Makes MP3 copies in the background, if the builder added an encoder (spec 6.8, REQ-REC-9). A standard build has
// none: then nothing here runs. A recording, a deletion and a reset come first; an unfinished copy is thrown away.
#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <vector>

#include "platform/mp3_encoder.h"
#include "platform/platform.h"
#include "services/library.h"

namespace services {

class Compact {
 public:
  using Encoder = std::function<platform::Mp3Result(const platform::Mp3Job&)>;
  // `may` is asked before and during the work: false while something else needs the processor or the card.
  Compact(platform::Board& board, Library& library, Encoder encoder, std::function<bool()> may);
  void start();
  // Asks for a copy. True if there will be one: not without an encoder, and not again after a failure (REQ-ENC-5).
  bool want(uint32_t number);
  bool working() const { return current_ != 0 || waiting_ != 0; }   // delays sleep until done (REQ-PWR-3)
  void forget(uint32_t number);                    // it is being deleted; 0 is every note

 private:
  void run();
  platform::Mp3Result make(uint32_t number);
  platform::Board& board_;
  Library& library_;
  const Encoder encoder_;
  const std::function<bool()> may_;
  std::unique_ptr<platform::Mutex> mutex_;
  std::unique_ptr<platform::Signal> wake_;
  std::vector<uint32_t> queue_, failed_;           // guarded by mutex_
  std::atomic<uint32_t> current_{0};
  std::atomic<int> waiting_{0};
  std::atomic<bool> drop_{false};
};

}  // namespace services
