// The settings only the extended app can make, such as the zone (spec 6.12).
// Applies every write of the extension, and hands key and language on to the application.
#pragma once
#include <memory>
#include <string>

#include "core/sync/extension.h"
#include "platform/platform.h"
#include "services/device_state.h"

namespace services {

class DeviceSettings {
 public:
  DeviceSettings(platform::Board& board, SyncHost& host);
  // From any task. Returns the reply to send; `ok` means it is stored.
  std::string apply(std::string_view written);
  std::string describe();
  timing::Zone zone();
  // The network's time wins over the app's (REQ-TIM-2).
  void networkTime(int64_t utc);
  int64_t lastNetworkTime();          // 0: never, or the clock was lost since
  void forget();                      // Reset

 private:
  bool keep(const char* key, const std::string& value);
  platform::Board& board_;
  SyncHost& host_;
  std::unique_ptr<platform::Mutex> writing_;        // one change at a time, also while the store works
  std::unique_ptr<platform::Mutex> lock_;           // guards the values, only while they are copied
  timing::Zone zone_;
  int64_t networkTime_ = 0;
};

}  // namespace services
