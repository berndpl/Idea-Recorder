// Internet radio: one task that reads, decodes and plays one stream (spec 2.9).
#pragma once
#include <atomic>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/net/http_client.h"
#include "core/radio/icy.h"
#include "core/radio/resample.h"
#include "platform/platform.h"
#include "services/net_adapter.h"

namespace services {

enum class RadioState : uint8_t { Stopped, Connecting, Buffering, Playing, StationUnavailable, Failed };

// Called on the radio's task; must not wait.
class RadioHost {
 public:
  virtual ~RadioHost() = default;
  virtual void radio(RadioState state, const std::string& title) = 0;  // after every change
  // The output belongs to the radio while it plays, so a cue such as the volume note cannot open it. Before each piece
  // of sound the radio asks whether a cue begins or still sounds, plays itself half as loud then, and lets mix() add it.
  virtual bool cueing() = 0;
  virtual void mix(int16_t* samples, size_t count) = 0;
};

class Radio {
 public:
  Radio(platform::Board& board, RadioHost& host);
  static constexpr size_t kStack = 28 * 1024;     // the decoder needs about 16 KB for one frame
  void start();

  // From any task, without waiting. Wi-Fi must be up: the application joins it first (REQ-OFF-4).
  void play(int station);                         // also changes the station
  void stop();                                    // ends within 5 s, in sound at once
  void setLoudness(float factor) { loudness_ = factor; }  // 0 to 1, as the player maps the Volume setting
  bool active() const { return active_; }         // app sync pauses meanwhile

  // Plays one station until it is stopped, changed or fails. Public for tests.
  void run(const std::string& url);
  bool next(std::string& url);                    // takes the last request; false if there is none

 private:
  enum class Turn : uint8_t { Going, Ended, NoSound, NotMusic };
  bool halted() const { return changes_ != served_; }
  net::Fault connect(const std::string& url);
  net::Fault fill(int64_t limitMs);
  Turn decode();
  void tell(RadioState s);

  // Stations send 5 to 16 s of sound at once and then only as much as is played (measured 2026-12-26), so whatever is not
  // taken at the start never comes back as a reserve. External memory has room for it.
  static constexpr size_t kKeep = 160 * 1024;     // 10 s at 128 kbit/s
  static constexpr size_t kRing = 288 * 1024;     // the rest lets the sound move to the front only every 8 s
  // 3 s before the first sound. With 1.5 s a station on another continent ran dry once within the first 20 s, because
  // the connection was not up to speed yet (2026-12-26). Stations send this much at once, so it costs about a second.
  static constexpr size_t kStartAt = 48 * 1024;
  static constexpr size_t kMostStartAt = 96 * 1024;  // 6 s; each time the sound runs out, twice as much is collected
  static constexpr size_t kFrame = 4 * 1024;      // more than two of the largest frames of common streams

  platform::Board& b_;
  RadioHost& host_;
  BoardTransport transport_;
  uint8_t *ring_, *net_;
  std::unique_ptr<platform::Signal> signal_;
  std::unique_ptr<net::Client> client_;
  std::unique_ptr<struct Decoder> decoder_;
  std::atomic<int> station_{-1};
  std::atomic<uint32_t> changes_{0};
  std::atomic<bool> active_{false};
  std::atomic<float> loudness_{0.5f};

  // Only the radio's task touches these.
  uint32_t served_ = 0;
  size_t from_ = 0, to_ = 0;                      // sound bytes waiting in ring_, moved to the front when needed
  radio::Icy icy_;
  radio::Resampler resampler_;
  radio::Gain gain_;
  std::vector<int16_t> pcm_;
  RadioState state_ = RadioState::Stopped;
  bool open_ = false;
  int junk_ = 0;                                  // bytes skipped since the last good frame

 public:
  ~Radio();
};

}  // namespace services
