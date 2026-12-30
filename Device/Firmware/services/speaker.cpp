#include "services/speaker.h"

#include <algorithm>
#include <utility>

#include "core/audio/level.h"
#include "core/audio/wav.h"

namespace services {

using platform::Lock;
using sound::Cue;
using sound::CueStream;

// Two seconds read ahead hide a slow card from the ear.
constexpr uint32_t kAhead = 2 * audio::kRate, kStartAfter = audio::kRate / 4;
// The output stays awake this long, so that sounds in quick succession need not wait for it again.
constexpr int64_t kStayOpenMs = 1500;

Speaker::Speaker(platform::Board& board, Library& library)
    : board_(board), library_(library), mutex_(board.tasks().mutex()), wake_(board.tasks().signal()),
      feedWake_(board.tasks().signal()), held_(board.tasks().signal()) {}

bool Speaker::begin(std::function<void()> changed) {
  changed_ = std::move(changed);
  auto* room = static_cast<int16_t*>(board_.allocate(kAhead * sizeof(int16_t)));
  if (!room) return false;
  ring_.use(room, kAhead);
  board_.tasks().start("sound", platform::Priority::Audio, 4096, [this] { runOutput(); });
  board_.tasks().start("feed", platform::Priority::Normal, 6144, [this] { runFeed(); });
  return true;
}

void Speaker::choose(const sound::Choices& choices) {
  Lock lock(*mutex_);
  choices_ = choices;
}

void Speaker::cue(Cue cue) {
  {
    Lock lock(*mutex_);
    if (!sound::plays(cue, choices_, hold_ == Hold::Capture)) return;
    if (hold_ == Hold::Radio) radioCue_ = cue;
    else if (sound::answersPress(cue)) press_ = cue;
    else if (eventCount_ < int(std::size(events_))) events_[eventCount_++] = cue;
  }
  wake_->set();
}

void Speaker::play(uint32_t note) {
  {
    Lock lock(*mutex_);
    if (playback_ == Playback::Playing || hold_ != Hold::None) return;
    wanted_ = note, playback_ = Playback::Playing;
  }
  feedWake_->set();
}

void Speaker::haltNote() {
  if (playback_ != Playback::Playing) return;
  if (wanted_) wanted_.reset(), playback_ = Playback::Stopped;   // the file was not opened yet
  else stop_ = true;
}

void Speaker::stop() {
  {
    Lock lock(*mutex_);
    haltNote();
  }
  wake_->set();
}

Playback Speaker::playback() {
  Lock lock(*mutex_);
  return playback_;
}

bool Speaker::hold(Hold kind) {
  // The radio gives the output back within a moment of its end, and only then may the microphone open.
  for (int i = 0; kind == Hold::Capture && i < 600; i++) {
    { Lock lock(*mutex_); if (hold_ != Hold::Radio) break; }
    board_.tasks().sleep(10);
  }
  {
    Lock lock(*mutex_);
    if (kind == Hold::Radio && hold_ == Hold::Capture) return false;
    if (hold_ != kind) quiet_ = false;
    haltNote();
    hold_ = kind, radioCue_.reset();
    if (kind == Hold::Capture) {
      chime_.reset(), press_.reset(), eventCount_ = 0;
      if (sound::plays(Cue::RecordingStarts, choices_, false)) chime_ = Cue::RecordingStarts;
    }
  }
  wake_->set();
  for (;;) {
    held_->wait(1000);
    Lock lock(*mutex_);
    if (quiet_ || hold_ != kind) return true;
  }
}

void Speaker::release(Hold kind) {
  {
    Lock lock(*mutex_);
    if (hold_ != kind) return;                         // somebody else's
    if (hold_ == Hold::Capture && sound::plays(Cue::RecordingEnds, choices_, false)) chime_ = Cue::RecordingEnds;
    hold_ = Hold::None, quiet_ = false;
  }
  wake_->set();
}

void Speaker::beginCapture() { hold(Hold::Capture); }
void Speaker::endCapture() { release(Hold::Capture); }
void Speaker::lend() { hold(Hold::Radio); }
void Speaker::takeBack() { release(Hold::Radio); }

std::optional<Cue> Speaker::radioCue() {
  Lock lock(*mutex_);
  return std::exchange(radioCue_, std::nullopt);
}

// ---- The output task ------------------------------------------------------

void Speaker::runOutput() {
  for (;;) {
    std::optional<Cue> next;
    bool note = false, quiet = false;
    {
      Lock lock(*mutex_);
      const bool fed = feed_ == Feed::Filling || feed_ == Feed::AllRead || feed_ == Feed::Failed;
      if (fed && stop_) note = true;               // first of all, so that the file is closed soon
      else if (quiet_) {}
      else if (chime_) next = std::exchange(chime_, std::nullopt);
      else if (hold_ == Hold::Capture) quiet = true;
      else if (press_) next = std::exchange(press_, std::nullopt);
      else if (eventCount_) next = events_[0], std::copy(events_ + 1, events_ + eventCount_--, events_);
      else if (hold_ == Hold::Radio) quiet = true;
      else note = fed && (feed_ != Feed::Filling || ring_.filled() >= kStartAfter);
    }
    if (next) sing(*next);
    else if (note) playNote();
    else if (quiet) {
      shut();
      {
        Lock lock(*mutex_);
        quiet_ = hold_ != Hold::None;              // it may have been released meanwhile
      }
      held_->set();
    } else if (!wake_->wait(isOpen_ ? kStayOpenMs : 60000)) shut();
  }
}

bool Speaker::open() {
  if (!isOpen_) isOpen_ = board_.audio().openOutput(audio::kRate);
  return isOpen_;
}

void Speaker::shut() {
  if (!isOpen_) return;
  board_.audio().drain();
  board_.audio().closeOutput();
  isOpen_ = false;
}

bool Speaker::write(const int16_t* samples, size_t count) {
  while (count) {
    const size_t n = board_.audio().write(samples, count);
    if (!n) return false;
    samples += n, count -= n;
  }
  return true;
}

void Speaker::sing(Cue cue) {
  if (!open()) return;
  CueStream stream;
  {
    Lock lock(*mutex_);
    stream = CueStream(cue, choices_.theme, choices_.volume);
  }
  while (const size_t n = stream.render(block_, kBlock))
    if (!write(block_, n)) return;
}

void Speaker::playNote() {
  CueStream extra;                                 // an event sound over the note
  Playback result = Playback::Failed;
  bool hush = false;
  for (;;) {
    Feed feed;
    float gain;
    {
      Lock lock(*mutex_);
      feed = feed_, gain = sound::gain(choices_.volume), hush = hold_ == Hold::Capture;
      if (stop_) { result = Playback::Stopped; break; }
      if (extra.done() && eventCount_) {
        extra = CueStream(events_[0], choices_.theme, choices_.volume);
        std::copy(events_ + 1, events_ + eventCount_--, events_);
      }
    }
    if (feed == Feed::Failed || !open()) break;
    const audio::Ring::Span span = ring_.peek(kBlock);
    if (!span.count) {
      if (feed == Feed::AllRead) { result = Playback::Ended; break; }
      wake_->wait(20);                             // the card is slower than the sound: wait for it
      continue;
    }
    audio::scale(span.data, block_, span.count, gain);
    extra.mix(block_, span.count);
    if (!write(block_, span.count)) break;
    ring_.consume(span.count);
  }
  while (!hush && !extra.done()) {                 // an event sound is heard whole
    const size_t n = extra.render(block_, kBlock);
    if (!write(block_, n)) break;
  }
  if (result == Playback::Ended) board_.audio().drain();
  {
    Lock lock(*mutex_);
    feed_ = Feed::Ending, result_ = result;
  }
  feedWake_->set();
}

// ---- The feeding task: card to ring ---------------------------------------

void Speaker::runFeed() {
  for (;;) {
    std::optional<uint32_t> note;
    {
      Lock lock(*mutex_);
      note = std::exchange(wanted_, std::nullopt);
      if (note) feed_ = Feed::Opening, stop_ = false;
    }
    if (note) feedNote(*note);
    else feedWake_->wait(60000);
  }
}

void Speaker::feedNote(uint32_t note) {
  std::unique_ptr<Reader> file = library_.read(note, Part::Audio);
  const auto readAll = [&](void* to, size_t size) {
    auto* at = static_cast<uint8_t*>(to);
    while (size) {
      const int n = file->read(at, size);
      if (n <= 0) return false;
      at += n, size -= size_t(n);
    }
    return true;
  };
  std::optional<audio::WavData> data;
  if (file) data = audio::parseWav(file->size(), [&](uint32_t at, void* to, size_t n) { return file->seek(at) && readAll(to, n); });
  const bool ok = data && file->seek(data->offset);
  uint32_t left = ok ? data->samples : 0;
  ring_.reset();                                   // the output task touches it only from Filling to Ending
  const auto change = [&](Feed to) {
    {
      Lock lock(*mutex_);
      if (feed_ == Feed::Ending) return false;
      feed_ = to;
      if (to == Feed::Ending) result_ = Playback::Stopped;
    }
    wake_->set();
    return true;
  };
  bool stopped;
  {
    Lock lock(*mutex_);
    stopped = stop_;
  }
  change(stopped ? Feed::Ending : ok ? Feed::Filling : Feed::Failed);
  while (left) {
    if (ring_.capacity() - ring_.filled() < kPiece) {
      feedWake_->wait(50);
      if (!change(Feed::Filling)) break;
      continue;
    }
    const size_t n = std::min<size_t>(left, kPiece);
    if (!readAll(piece_, n * sizeof(int16_t))) { change(Feed::Failed); break; }
    ring_.write(piece_, n);
    left -= uint32_t(n);
    if (!change(left ? Feed::Filling : Feed::AllRead)) break;
  }
  for (;;) {
    {
      Lock lock(*mutex_);
      if (feed_ == Feed::Ending) break;
    }
    feedWake_->wait(1000);
  }
  file.reset();
  {
    Lock lock(*mutex_);
    feed_ = Feed::Idle;
    if (!wanted_) playback_ = result_;
  }
  if (changed_) changed_();
}

}  // namespace services
