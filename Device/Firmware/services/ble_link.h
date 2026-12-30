// The Bluetooth side of the Ideas app: note transfer (spec 5.7), Wi-Fi setup and the settings extension (6.12).
// The Bluetooth task only leaves messages here; one task of ours does all the work, so nothing it waits for can
// disturb the radio. Each linked app has its own command and reply: a second phone cannot break the first one's.
#pragma once
#include <atomic>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/ble/protocol.h"
#include "platform/platform.h"
#include "services/connection.h"
#include "services/device_settings.h"
#include "services/device_state.h"
#include "services/library.h"

namespace services {

class BleLink : public platform::BluetoothEvents {
 public:
  static constexpr int64_t kStall = 8 * 1000;       // REQ-PWR-3
  static constexpr int64_t kDeleteWait = 8 * 1000;  // `busy` has to arrive within 10 s
  static constexpr size_t kMaxPeers = 3;

  BleLink(platform::Board& board, Library& library, Connection& connection, DeviceSettings& settings, SyncHost& host);
  bool start(size_t stackBytes = 6144);             // its task, and Bluetooth under the host's name
  int64_t step();                                   // work through what waits; returns the time to wait, for tests

  // Hooks of Connection.
  void status(int peer, const std::string& text);
  void nearbyChanged();

  void pause(bool on) { paused_ = on, wake_->set(); }   // ends transfers and starts none: Delete all, Reset
  bool moving();                                    // a reply made progress within the last 8 s
  int64_t lastRequestMs() const { return lastRequest_; }

  void connected(int peer) override;
  void disconnected(int peer) override;
  void paired(int peer, bool ok) override;
  void written(int peer, platform::Characteristic c, std::string_view value) override;
  std::string valueOf(int peer, platform::Characteristic c) override;

 private:
  enum class What : uint8_t { Connected, Gone, Paired, Written, Notify, Nearby, Ready };
  struct Message { What what; int peer; platform::Characteristic to; std::string value; };
  struct Row { uint32_t number, bytes; int64_t created; bool text; };
  struct Reply {                                    // `list`, `text` or `get` in progress
    ble::Header head;
    std::unique_ptr<Reader> reader;                 // of a file, or
    std::vector<Row> rows;                          // the list, from row `row`; `rest` is what a packet left over
    size_t row = 0;
    std::string rest;
    uint32_t at = 0;
    bool started = false;
    std::string packet;                             // ready, but there was no room yet
    int64_t progress = 0;
  };
  struct Deletion { ble::Command command; int64_t until; };
  struct Note { platform::Characteristic to; std::string value; };
  struct Peer {
    int id = 0;
    bool linked = false;
    std::deque<Note> notes;                         // small notifications that wait for room
    int64_t notesSince = 0;
    std::unique_ptr<Reply> reply;
    std::optional<Deletion> deletion;               // waits until nothing uses the note
  };

  void post(Message m);
  void take(Message& m);
  Peer* peer(int id);
  void command(Peer& p, std::string_view text);
  void answer(Peer& p, std::string text) { p.notes.push_back({platform::Characteristic::Replies, std::move(text)}); }
  void end(Peer& p, SyncEvent event);
  void beginList(Peer& p);
  void beginText(Peer& p, uint32_t number);
  void beginAudio(Peer& p, const ble::Command& c);
  void begin(Peer& p, std::unique_ptr<Reply> r);
  bool tryDelete(Peer& p, Deletion& d);             // true once it is answered
  bool pump(Peer& p);                               // true if something moved
  bool fill(Reply& r, size_t room);                 // the next packet; false if the data cannot be read

  platform::Board& board_;
  Library& library_;
  Connection& connection_;
  DeviceSettings& settings_;
  SyncHost& host_;
  std::unique_ptr<platform::Mutex> lock_;           // guards inbox_ only
  std::unique_ptr<platform::Signal> wake_;
  std::deque<Message> inbox_;
  std::vector<Peer> peers_;                         // only our task
  std::atomic<int64_t> lastProgress_{-kStall}, lastRequest_{0};
  std::atomic<bool> replying_{false}, paused_{false};
};

}  // namespace services
