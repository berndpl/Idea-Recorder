// The local HTTP routes of the Ideas app (spec 5.3 to 5.6), and nothing else: every other path is a 404.
// A few equal tasks share one listener. Each serves one request and closes; the app opens a connection per request.
#pragma once
#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "core/sync/http.h"
#include "platform/platform.h"
#include "services/connection.h"
#include "services/device_state.h"
#include "services/library.h"

namespace services {

class HttpServer {
 public:
  static constexpr int kTasks = 3;                  // one may send a large file, one may face a stalled reader
  static constexpr uint32_t kLarge = 16 * 1024;
  static constexpr int64_t kStall = 15 * 1000, kRequest = 10 * 1000;
  // While all tasks are taken, a reader may not stall for long, and has to take 20 KB/s after 5 s: three clients that ask
  // for a long list and do not read it would otherwise keep the Ideas app waiting. It asks again if it was the slow one.
  static constexpr int64_t kCrowdedStall = 5000, kCrowdedPerMs = 20, kCrowdedAfter = 5000;
  bool tooSlow(int64_t began, uint64_t sent) const;
  static constexpr int64_t kCrowded = 1200;         // for a whole request while nobody is left to accept others

  HttpServer(platform::Board& board, Library& library, Connection& connection, SyncHost& host, int port);
  void start(size_t stackBytes = 6144);
  // Off closes the port and ends running requests before it returns to its caller's next step (REQ-LOC-1).
  void serve(bool on);
  void handle(platform::Stream& stream);            // one request on an open connection

  // For the sleep rules (REQ-PWR-3): a transfer that moves delays sleep; a pause between requests does for 10 minutes.
  bool moving();
  int64_t lastRequestMs() const { return lastRequest_; }

 private:
  struct Call { platform::Stream& stream; const http::Request& request; };
  void run(int slot);
  bool send(platform::Stream& s, std::string_view bytes);
  bool reply(platform::Stream& s, int status, std::string_view type, std::string_view body, std::string_view extra = {});
  bool json(platform::Stream& s, std::string_view body) { return reply(s, 200, "application/json", body); }
  bool say(platform::Stream& s, int status, std::string_view sentence);     // plain text; 503 also says when to retry
  void route(const Call& c);
  void notes(const Call& c);
  bool noteJson(const model::Note& note, std::string& out, bool whole = true);   // not whole: without what lies on the card
  struct Counted { uint32_t revision = 0, offset = 0, limit = 0, others = 0; uint64_t length = 0; bool operator==(const Counted&) const = default; };
  void forget(const Counted& wrong);
  void file(const Call& c, Part part, const char* type);
  void screenshot(const Call& c);
  void copy(const Call& c, Reader& reader, const char* type, uint32_t note);
  void device(const Call& c);
  std::string openai();
  std::string saved();
  void network(const Call& c, NetworkChange change);

  platform::Board& board_;
  Library& library_;
  Connection& connection_;
  SyncHost& host_;
  const int port_;
  std::unique_ptr<platform::Mutex> lock_, accepting_;
  std::unique_ptr<platform::Signal> wake_;
  std::shared_ptr<platform::Listener> listener_;    // guarded by lock_
  Counted counted_[24];                            // lengths of list pages, enough for 1200 notes; guarded by lock_
  size_t nextCounted_ = 0;
  Counted firstIs_;                                // what first_ answers; two answers may well have the same length
  std::string first_;                              // the first page, up to 48 KB, in external memory
  std::shared_ptr<platform::Stream> streams_[kTasks];
  bool on_ = false;
  std::atomic<bool> large_{false};
  std::atomic<int> active_{0}, reading_{0};         // tasks with a connection; those still without its whole request
  std::atomic<int64_t> lastProgress_{0}, lastRequest_{0};
};

}  // namespace services
