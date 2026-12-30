// What the links to the Ideas app need from the rest of the application. The application implements it once.
// Called from the connection tasks and, for `name` and the getters, also from the Bluetooth task:
// every call must be safe from any task. Getters answer from memory. Nothing here may wait for the network.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/model/note.h"
#include "core/model/settings.h"

namespace services {

struct KeyState {
  bool configured = false;
  std::string hint;                   // the last four characters, never more
  const char* status = "unknown";     // unknown, working, invalid, nocredit or ratelimited
  int64_t checked = 0;                // UTC seconds, 0 if never
  bool checking = false;
};
enum class KeyCheck : uint8_t { Started, NoKey, Busy };

// How the online work was done; the app shows it. Every part may be missing.
struct Origin {
  std::string model;                  // names joined with +
  std::string languages;              // codes joined with commas, most likely first
  std::string formattedBy, skipped;   // the model that formatted the text, or why there is no formatted text
  std::optional<double> formattedCost;
  bool translated = false;            // the formatted text is a translation
};

enum class SyncEvent : uint8_t {
  Started,      // a note's text or audio begins to move
  Delivered,    // all of it left the device
  Stopped,      // it ended early
  Deleted,      // the app deleted the note: same feedback as a deletion on the device
};

class SyncHost {
 public:
  virtual ~SyncHost() = default;
  virtual std::string name() = 0;                           // one name for Bonjour and Bluetooth
  virtual int battery() = 0;                                // percent, or -1

  virtual std::vector<std::string> stations() = 0;
  virtual int station() = 0;
  virtual bool setStation(int position) = 0;                // setters return true once it is stored
  virtual std::string perspective() = 0;
  virtual bool setPerspective(std::string_view id) = 0;
  virtual model::Language language() = 0;
  virtual bool setLanguage(model::Language language) = 0;

  virtual KeyState key() = 0;
  virtual bool setKey(std::string_view key) = 0;            // empty removes it, and with it the consent (REQ-PRV-8)
  virtual KeyCheck checkKey() = 0;                          // only starts it

  // True only if this device will still make, or has made, insights for the note. False while online processing is off.
  virtual bool makesInsights(const model::Note& note) = 0;
  virtual Origin origin(const model::Note& note) = 0;
  // An MP3 copy is being made or will be; asking may start it. The standard build has no encoder.
  virtual bool compactComing(uint32_t) { return false; }
  // Playback, recording or online work holds the note. With `release`, online work on it should stop (REQ-DEL-2).
  virtual bool inUse(uint32_t number, bool release) = 0;
  virtual void sync(SyncEvent event, uint32_t number) = 0;  // must only note it and return
};

}  // namespace services
