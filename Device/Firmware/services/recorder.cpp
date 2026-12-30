#include "services/recorder.h"

#include <algorithm>
#include <utility>

#include "core/power/battery.h"

namespace services {

using platform::Lock;

namespace {
constexpr uint32_t kRate = 16000;
constexpr uint32_t kLimit = audio::kLimitSeconds * kRate;
// 8 KB pieces suit a card better than many small ones. The ring holds a whole number of them, 10.2 s: more than
// twice the 2 s that a card may pause, and the 4 s that it may take to begin a new file.
constexpr uint32_t kPiece = 4096, kRing = 40 * kPiece;
// The file must be valid at least every 5 s (REQ-REC-3). Half of that leaves room for a card that pauses.
constexpr uint32_t kCheckpoint = 5 * kRate / 2;
constexpr uint32_t kBatteryLook = 5 * kRate;
constexpr uint64_t kNearlyFull = 2 * 1000 * 1000;  // REQ-REC-4
constexpr uint64_t kNoRoom = 128 * 1024;           // a failed write with less than this free means a full card
}  // namespace

Recorder::Recorder(platform::Board& board, Library& library, Speaker& speaker)
    : board_(board), library_(library), speaker_(speaker), mutex_(board.tasks().mutex()),
      captureGo_(board.tasks().signal()), storeGo_(board.tasks().signal()) {}

bool Recorder::begin(std::function<void()> changed) {
  changed_ = std::move(changed);
  auto* ring = static_cast<int16_t*>(board_.allocate(kRing * sizeof(int16_t)));
  auto* stretch = static_cast<int16_t*>(board_.allocate(audio::LevelMeter::kStretch * sizeof(int16_t)));
  auto* moments = static_cast<uint32_t*>(board_.allocate(audio::kMostMoments * sizeof(uint32_t)));
  if (!ring || !stretch || !moments) return false;
  ring_.use(ring, kRing), meter_.emplace(stretch), moments_.emplace(moments);
  board_.tasks().start("capture", platform::Priority::High, 4096, [this] { for (;;) capture(); });
  board_.tasks().start("store", platform::Priority::Normal, 6144, [this] { for (;;) store(); });
  return true;
}

Recorder::Refusal Recorder::start(bool held) {
  const CardState card = library_.state();
  const platform::PowerState power = board_.power().read();
  const bool space = library_.enoughSpace();
  int64_t utc = 0;
  if (!board_.clock().utc(utc)) utc = 0;           // REQ-TIM-3: no invented time
  {
    Lock lock(*mutex_);
    if (state_ != State::Idle || !meter_) return Refusal::Busy;
    if (card == CardState::ReadOnly) return Refusal::ReadOnly;
    if (card != CardState::Ready) return Refusal::NoCard;
    if (!space) return Refusal::StorageFull;
    if (!power::safeToRecord(power.millivolts, power.computer)) return Refusal::BatteryLow;
    state_ = State::Starting, held_ = held, createdUtc_ = utc;
    captureWanted_ = storeWanted_ = true;
    end_ = End::None, captured_ = lost_ = 0, captureDone_ = false;
    ring_.reset(), moments_->reset(), outcome_.reset();
  }
  // The file is begun while the chime plays. If that takes longer, the ring keeps the first sounds.
  captureGo_->set(), storeGo_->set();
  return Refusal::None;
}

void Recorder::stop(End reason) {
  Lock lock(*mutex_);
  End none = End::None;
  if (state_ != State::Idle) end_.compare_exchange_strong(none, reason);
}

uint32_t Recorder::moment(int64_t pressedMs) {
  Lock lock(*mutex_);
  if (state_ != State::Recording || ended() || pressedMs < startedMs_) return 0;
  return moments_->add(uint32_t(pressedMs - startedMs_));
}

Recorder::Progress Recorder::progress() {
  Lock lock(*mutex_);
  return {state_, held_, captured_.load() / (kRate / 1000), moments_ ? moments_->count() : 0};
}

std::optional<Recorder::Outcome> Recorder::takeOutcome() {
  Lock lock(*mutex_);
  return std::exchange(outcome_, std::nullopt);
}

void Recorder::setState(State s) {
  {
    Lock lock(*mutex_);
    state_ = s;
    if (s == State::Recording) startedMs_ = board_.clock().ms();
  }
  if (changed_) changed_();
}

// ---- The capturing task ---------------------------------------------------

void Recorder::capture() {
  bool wanted;
  {
    Lock lock(*mutex_);
    wanted = std::exchange(captureWanted_, false);
  }
  if (!wanted) {
    captureGo_->wait(60000);
    return;
  }
  platform::Audio& mic = board_.audio();
  speaker_.beginCapture();                         // the whole chime, then silence
  // Let go while the chime was playing: there is nothing to record, and the result is No audio.
  const bool open = !ended() && mic.openInput();
  if (open) setState(State::Recording);
  else if (!ended()) stop(End::MicrophoneError);
  uint32_t heard = 0, dropped = 0;
  while (open && heard < kLimit) {
    // Asked before reading: what was said up to the release is still in the microphone's buffer.
    const bool last = ended();
    const size_t n = mic.read(read_, std::min<size_t>(kRead, kLimit - heard));
    if (!n) { stop(End::MicrophoneError); break; }
    dropped += uint32_t(n - ring_.write(read_, n));
    heard += uint32_t(n);
    captured_ = heard;
    storeGo_->set();
    if (last) break;
  }
  if (heard >= kLimit) stop(End::Limit);
  if (open) lost_ = dropped + mic.lost(), mic.closeInput();
  setState(State::Finishing);
  speaker_.endCapture();                           // the falling chime does not wait for the card
  captureDone_ = true;
  storeGo_->set();
}

// ---- The storing task -----------------------------------------------------

// A card that was pulled out has no free bytes either, but it is not full.
bool Recorder::noRoom(Recording& file) { return library_.state() != CardState::Missing && file.freeBytes() < kNoRoom; }

void Recorder::store() {
  int64_t created = 0;
  bool wanted;
  {
    Lock lock(*mutex_);
    wanted = std::exchange(storeWanted_, false), created = createdUtc_;
  }
  if (!wanted) {
    storeGo_->wait(60000);
    return;
  }
  Outcome out;
  std::unique_ptr<Recording> file = library_.record(created);
  bool failed = !file, full = !file && library_.state() != CardState::Missing && !library_.enoughSpace();
  const auto fail = [&] {
    failed = true, full = noRoom(*file);
    stop(End::CardError);
  };
  if (failed) stop(End::CardError);
  meter_->reset();
  uint32_t checked = 0, looked = 0;
  bool weak = false;
  for (;;) {
    const bool done = captureDone_;                // asked before looking into the ring
    if (!done && ring_.filled() < kPiece) { storeGo_->wait(200); continue; }
    const audio::Ring::Span span = ring_.peek(kPiece);
    if (!span.count) break;
    if (!failed) {
      if (file->append(span.data, span.count)) meter_->add(span.data, span.count), out.samples += uint32_t(span.count);
      else fail();
    }
    ring_.consume(span.count);
    if (failed) continue;
    if (out.samples - checked >= kCheckpoint) {
      checked = out.samples;
      if (!file->checkpoint()) { fail(); continue; }
    }
    if (file->freeBytes() < kNearlyFull) stop(End::NearlyFull);
    if (out.samples - looked >= kBatteryLook) {    // twice in a row, so that one bad reading ends nothing
      looked = out.samples;
      const platform::PowerState p = board_.power().read();
      const bool low = !power::safeToRecord(p.millivolts, p.computer);
      if (low && weak) stop(End::BatteryLow);
      weak = low;
    }
  }

  out.end = end_, out.lost = lost_;
  const bool usable = meter_->usable();
  meter_->wave(out.note.wave);
  if (!file) out.result = full ? Result::StorageFull : Result::Failed;
  else if (failed || out.end == End::MicrophoneError) {
    out.result = full ? Result::StorageFull : Result::Failed;
    if (!out.samples) file->discard();
    else if (!file->finishFailed(out.note)) out.note.number = 0;   // found again when the card is readable
  } else if (!usable) {
    out.result = Result::NoAudio;
    if (!file->discard()) board_.log("recording without sound could not be removed");
  } else {
    // Nothing writes Moments any more: the state is Finishing.
    out.result = Result::Saved;
    if (!file->finish(std::vector<uint32_t>(moments_->begin(), moments_->end()), out.note)) {
      out.result = noRoom(*file) ? Result::StorageFull : Result::Failed;
      if (!file->finishFailed(out.note)) out.note.number = 0;
    }
  }
  file.reset();
  {
    Lock lock(*mutex_);
    outcome_ = std::move(out), state_ = State::Idle;
  }
  if (changed_) changed_();
}

}  // namespace services
