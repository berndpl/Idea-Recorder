// Makes a recording: microphone, a ring in external memory, card. The screen, the network and the card are never
// waited for while sound comes in (REQ-CAP-3).
#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <optional>

#include "core/audio/level.h"
#include "core/audio/moments.h"
#include "core/audio/ring.h"
#include "platform/platform.h"
#include "services/library.h"
#include "services/speaker.h"

namespace services {

class Recorder {
 public:
  enum class Refusal : uint8_t { None, Busy, NoCard, ReadOnly, StorageFull, BatteryLow };
  enum class End : uint8_t { None, Released, Pressed, Limit, NearlyFull, BatteryLow, MicrophoneError, CardError };
  enum class Result : uint8_t { Saved, NoAudio, Failed, StorageFull };
  enum class State : uint8_t { Idle, Starting, Recording, Finishing };   // Starting: the chime plays
  struct Outcome {
    Result result = Result::Failed;
    End end = End::None;                           // BatteryLow: show Charge now afterwards
    model::Note note;                              // number 0 if nothing was kept
    uint32_t samples = 0;                          // written to the card
    uint32_t lost = 0;                             // heard but not kept, because the card or this program was late
  };
  struct Progress { State state = State::Idle; bool held = false; uint32_t ms = 0, moments = 0; };

  Recorder(platform::Board& board, Library& library, Speaker& speaker);
  // Once at start-up: plans all memory and starts both tasks. `changed` is called on another task when the state
  // changed or an outcome is ready: only signal in it.
  bool begin(std::function<void()> changed = {});

  // None of these waits for sound or card.
  Refusal start(bool held);
  void stop(End reason);                           // the first reason counts; ignored when idle
  uint32_t moment(int64_t pressedMs);              // board time of the press; the Moment's number or 0
  Progress progress();
  std::optional<Outcome> takeOutcome();            // once per recording

 private:
  static constexpr size_t kRead = 512;             // 32 ms from the microphone
  void capture();
  void store();
  bool noRoom(Recording& file);
  void setState(State s);
  bool ended() const { return end_.load() != End::None; }

  platform::Board& board_;
  Library& library_;
  Speaker& speaker_;
  std::function<void()> changed_;
  std::unique_ptr<platform::Mutex> mutex_;
  std::unique_ptr<platform::Signal> captureGo_, storeGo_;

  // Guarded by mutex_.
  State state_ = State::Idle;
  bool held_ = false, captureWanted_ = false, storeWanted_ = false;
  int64_t startedMs_ = 0, createdUtc_ = 0;
  std::optional<audio::Moments> moments_;
  std::optional<Outcome> outcome_;

  std::atomic<End> end_{End::None};
  std::atomic<uint32_t> captured_{0}, lost_{0};
  std::atomic<bool> captureDone_{false};
  audio::Ring ring_;
  std::optional<audio::LevelMeter> meter_;         // owned by the storing task
  int16_t read_[kRead];                            // owned by the capturing task
};

}  // namespace services
