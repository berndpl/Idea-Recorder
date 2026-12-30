// What the battery voltage means: level, charging, low battery, history and time left (spec 4.9).
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace power {

// Below this voltage a running recording is ended and saved (REQ-REC-11).
// TO BE MEASURED under load on the reference board (open question Q15). Until then a careful value: the
// board's 3.3 V supply still has about 200 mV of room, and several percent of the charge remain for saving.
constexpr int kSafeRecordingMillivolts = 3500;
constexpr bool safeToRecord(int millivolts, bool computer) { return computer || millivolts >= kSafeRecordingMillivolts; }

// Charge of one lithium-ion cell, 0 to 100, from its voltage at light load.
int percentOf(int millivolts);

constexpr int kLowStarts = 10, kLowEnds = 15;                  // percent, REQ-PWR-8
constexpr int kChargingRise = 50;                              // millivolts, REQ-PWR-7
constexpr int64_t kChargingHeldMs = 30000;

struct Reading { int64_t utc; uint16_t millivolts; uint8_t percent; bool charging; };
enum class Range : uint8_t { SinceCharge, Day, Week };

// The program starts anew after every sleep, so everything that must outlast sleep is in pack():
// low battery, the level a charger is recognized against, and the history.
class Battery {
 public:
  // nowMs counts since start. utc is 0 while the clock is not set; such readings are not kept in the history.
  void update(int millivolts, bool computer, int64_t nowMs, int64_t utc);
  bool known() const { return count_ > 0; }
  int millivolts() const { return level_; }                    // without single outliers
  int percent() const { return percentOf(level_); }
  bool charging() const { return computer_ || charging_; }
  bool computer() const { return computer_; }
  bool low() const { return low_; }                            // the state, also while charging
  bool mustRest() const { return low_ && !charging(); }        // show Charge now and sleep

  std::vector<Reading> history(Range range, int64_t utc) const;   // oldest first
  // Seconds until empty at the pace since the last charge, or nothing while it cannot be told (REQ-PWR-9).
  std::optional<int64_t> timeLeft() const;

  std::string pack() const;                                    // at most kMostReadings * 8 + 16 bytes
  bool unpack(std::string_view packed);                        // false, and unchanged, if damaged
  static constexpr size_t kMostReadings = 512;

 private:
  void keep(int64_t utc);
  size_t sinceCharge() const;                                  // index of the first reading after it
  int recent_[5] = {};
  int count_ = 0, next_ = 0;
  int64_t lastMs_ = 0;
  int level_ = 0;
  bool computer_ = false, charging_ = false, low_ = false;
  // Charging is a rise above rest_, its end a fall below peak_, each held for 30 s.
  int rest_ = 0, peak_ = 0;
  int64_t restMs_ = 0, changeMs_ = -1;
  std::vector<Reading> readings_;
};

}  // namespace power
