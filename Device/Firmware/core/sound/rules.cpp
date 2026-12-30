#include "core/sound/rules.h"

namespace sound {

constexpr int64_t kSteadyMs = 300, kSyncQuietMs = 4000;

bool plays(Cue cue, const Choices& c, bool capturing) {
  if (capturing) return false;
  if (cue == Cue::RecordingStarts || cue == Cue::RecordingEnds) return c.recordingSounds;
  return c.keys || isVolumeNote(cue);
}

Cue cueFor(Step step) {
  switch (step) {
    case Step::Forward: return Cue::Select;
    case Step::Next: return Cue::Switch;
    case Step::Back: case Step::Undo: return Cue::Back;
    case Step::Delete: return Cue::Deleted;
    case Step::SettingsHeld: return Cue::SettingsHeld;
    case Step::HomeHeld: return Cue::HomeHeld;
  }
  return Cue::Select;
}

std::optional<Cue> ComputerWatch::update(bool computer, int64_t now) {
  if (!started_) {
    started_ = true, seen_ = told_ = computer, since_ = now;
    return {};
  }
  if (computer != seen_) seen_ = computer, since_ = now;
  if (seen_ == told_ || now - since_ < kSteadyMs) return {};
  told_ = seen_;
  return seen_ ? Cue::ComputerAttached : Cue::ComputerDetached;
}

std::optional<Cue> SyncWatch::update(int64_t now) {
  if (!moved_ || now - last_ < kSyncQuietMs) return {};
  moved_ = false;
  return Cue::SyncDone;
}

}  // namespace sound
