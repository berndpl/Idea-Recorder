#include "services/compact.h"

#include <algorithm>

#include "core/audio/wav.h"

namespace services {

using platform::Lock;
using platform::Mp3Result;

Compact::Compact(platform::Board& board, Library& library, Encoder encoder, std::function<bool()> may)
    : board_(board), library_(library), encoder_(std::move(encoder)), may_(std::move(may)),
      mutex_(board.tasks().mutex()), wake_(board.tasks().signal()) {}

void Compact::start() {
  // Encoders keep their tables on the stack or the heap as they like; 32 KB is what the usual ones ask for.
  if (encoder_) board_.tasks().start("mp3", platform::Priority::Low, 32 * 1024, [this] { run(); });
}

bool Compact::want(uint32_t number) {
  if (!encoder_) return false;
  {
    Lock hold(*mutex_);
    if (std::count(failed_.begin(), failed_.end(), number)) return false;
    if (current_ == number || std::count(queue_.begin(), queue_.end(), number)) return true;
    queue_.push_back(number), waiting_++;
  }
  wake_->set();
  return true;
}

void Compact::forget(uint32_t number) {
  Lock hold(*mutex_);
  if (number) std::erase(queue_, number); else queue_.clear();
  waiting_ = int(queue_.size());
  if (current_ && (!number || current_ == number)) drop_ = true;
}

void Compact::run() {
  for (;;) {
    uint32_t number = 0;
    const bool may = may_();
    {
      Lock hold(*mutex_);
      if (may && !queue_.empty()) {
        number = queue_.front(), queue_.erase(queue_.begin());
        current_ = number, waiting_ = int(queue_.size()), drop_ = false;
      }
    }
    if (!number) { wake_->wait(waiting_ ? 500 : -1); continue; }
    const Mp3Result r = make(number);
    Lock hold(*mutex_);
    if (r == Mp3Result::Cancelled && !drop_) queue_.push_back(number);   // a recording came first: begin again later
    else if (r != Mp3Result::Done && !drop_) failed_.push_back(number), board_.log("[MP3] no copy of note " + std::to_string(number));
    waiting_ = int(queue_.size()), current_ = 0;
  }
}

Mp3Result Compact::make(uint32_t number) {
  model::Note note;
  if (!library_.find(number, note)) return Mp3Result::Failed;
  if (note.compact) return Mp3Result::Done;
  std::unique_ptr<Reader> in = library_.read(number, Part::Audio);
  std::unique_ptr<Writer> out = library_.writeCompact(number);
  if (!in || !out || in->size() <= audio::kWavHeader || !in->seek(audio::kWavHeader)) return Mp3Result::Failed;
  platform::Mp3Job job;
  job.samples = uint32_t(in->size() - audio::kWavHeader) / 2;
  job.read = [&](int16_t* to, int count) {
    const int n = in->read(to, size_t(count) * 2);
    return n < 0 ? -1 : n / 2;
  };
  job.write = [&](const uint8_t* data, size_t size) { return out->append(data, size); };
  job.progress = [&](int) { return !drop_ && may_(); };
  const Mp3Result r = encoder_(job);
  in.reset();                                      // the note is free again before its row changes
  if (r != Mp3Result::Done) return drop_ ? Mp3Result::Cancelled : r;
  return out->finish() ? Mp3Result::Done : Mp3Result::Failed;
}

}  // namespace services
