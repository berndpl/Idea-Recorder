// Transcripts, insights and formatted text, made in the background (spec 2.7, 4.7).
//
// One task works on one note at a time and holds one connection. Every decision about order and time is in
// core/online/retry.h, every byte of the provider's protocol in core/online/provider.h.
#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/net/http_client.h"
#include "core/online/provider.h"
#include "core/online/retry.h"
#include "platform/platform.h"
#include "services/library.h"
#include "services/net_adapter.h"

namespace services {

struct OnlineEvent {
  enum Kind : uint8_t {
    Connecting, Transcribing, TranscriptReady, NoSpeech, Summarizing,
    Finished,        // nothing is being sent any more: remove the three-dot symbol
    Failed,          // `problem` says why; comes before Finished
    KeyChecked,      // the answer to checkKey(): `problem` is None if the key works
  };
  Kind kind = Finished;
  uint32_t number = 0;                            // 0 for KeyChecked
  int part = 0, parts = 0;                        // while Transcribing, counted from 1
  online::Problem problem = online::Problem::None;
  std::vector<std::string> languages;             // with TranscriptReady, most likely first
};

// What the worker needs from the application. Called on the worker's task; must not wait, except connect().
class OnlineHost {
 public:
  virtual ~OnlineHost() = default;
  virtual model::Consent consent() = 0;
  virtual std::string apiKey() = 0;                 // empty if none is saved
  virtual model::Language language() = 0;
  virtual std::string perspective() = 0;
  virtual bool joined() = 0;                      // Wi-Fi is up
  virtual bool connect() = 0;                     // join a saved network; may take 14 s; false at once if there is none
  virtual bool allowed() = 0;                     // false while Connect is open or in low battery: nothing starts, running work stops
  virtual int64_t idleMs() = 0;                   // since the last press; large if none since waking
  virtual void event(const OnlineEvent& e) = 0;   // must only copy and signal
};

class Online {
 public:
  Online(platform::Board& board, Library& library, OnlineHost& host);

  static constexpr size_t kStack = 16 * 1024;     // the encrypted handshake runs on this task
  void start();                                   // starts the task; call once

  // From any task; none of these waits.
  void wake();                                    // at each start, unless only a timer woke the device
  void recorded(uint32_t number);                 // a kept recording goes first
  void transcribe(uint32_t number);               // the menu row: first of all, also after No speech
  void checkKey();                                // may be asked without consent; sends nothing of a note
  void keySaved();                                // a new key releases all notes
  void changed();                                 // consent, Connect, network or list changed: look again now
  void forget(uint32_t number);                   // hidden or being deleted: stop within 5 s, drop finished parts
  bool running() const { return number_ != 0 || checking_; }
  uint32_t current() const { return number_; }
  // Waiting work may still run in this waking period. The application delays sleep for it by at most
  // 3 minutes, and for running() until it ends.
  bool wantsAwake() const { return awake_ || running(); }

  // One round of work. Returns the time until the next look. Public for tests on simulated time.
  int64_t step();

 private:
  enum class End : uint8_t { Done, Later, Failed };  // Later: stopped without a fault, nothing counted
  struct Parts { uint32_t number = 0, samples = 0, next = 0; int64_t created = 0; std::vector<std::string> texts, languages; };
  struct Job { model::Note note; bool manual = false, urgent = false; };

  void takeRequests();
  bool pick(Job& job, int64_t& wait, bool& more);
  int64_t round(bool& more);                        // more: work waits that may start within a minute
  bool reach(uint32_t number);
  void runKeyCheck();
  bool stopNow();
  bool enough(const Job& job);                    // stop between two requests
  online::Problem exchange(net::Request r, std::string& reply);
  End work(Job& job);
  End transcript(Job& job, std::string& text);
  online::Problem listen(Job& job, Reader& reader, online::Transcription& out);
  End extras(Job& job, const std::string& text);
  End fail(Job& job, online::Problem p, bool hasText);
  void releaseOthers();
  // Changes the present row, not an old copy of it.
  bool change(model::Note& note, const std::function<void(model::Note&)>& edit);
  bool exists(const model::Note& note);
  void reject(bool rejected);
  void send(OnlineEvent e) { host_.event(e); }
  int64_t utc();

  // Finished parts of long notes, in a few small files that are used again and emptied after use. They hold
  // text of a note, so they go as soon as the note has its transcript or is deleted (REQ-ONL-3).
  static constexpr int kSlots = 4;
  Parts loadSlot(int i);
  Parts loadParts(const model::Note& note, uint32_t samples);
  bool saveParts(const Parts& p);
  void clearSlots(const std::function<bool(const Parts&)>& unwanted);

  platform::Board& b_;
  Library& library_;
  OnlineHost& host_;
  BoardTransport transport_;
  uint8_t* buffer_;
  std::unique_ptr<net::Client> client_;
  std::unique_ptr<platform::Mutex> mutex_;
  std::unique_ptr<platform::Signal> signal_;

  // Requests from other tasks, under the mutex.
  std::vector<uint32_t> manual_, fresh_, forget_;
  bool check_ = false, keySaved_ = false;
  bool wake_ = true;

  std::atomic<uint32_t> number_{0};
  std::atomic<bool> checking_{false}, abort_{false}, awake_{false};

  // Only the worker's task touches these.
  online::Pacer pacer_;
  int64_t deadline_ = 0;
  uint32_t seen_ = 0;                             // list revision of the last search that found nothing to do
  bool nothing_ = false, tidy_ = true, delayed_ = true;
  std::optional<bool> rejected_;                  // the provider refused the saved key; kept over sleep
};

}  // namespace services
