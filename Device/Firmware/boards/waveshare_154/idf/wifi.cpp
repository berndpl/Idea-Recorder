#include <atomic>
#include <algorithm>
#include <cstring>
#include <utility>

#include "boards/waveshare_154/idf/parts.h"
#include "boards/waveshare_154/logic/joining.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

namespace w154 {
namespace {
static_assert(WIFI_REASON_NO_AP_FOUND == 201 && WIFI_REASON_AUTH_FAIL == 202 && WIFI_REASON_HANDSHAKE_TIMEOUT == 204 &&
              WIFI_REASON_MIC_FAILURE == 14 && WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT == 15 &&
              WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD == 212, "numbers used in logic/joining.cpp");

constexpr EventBits_t kScanned = 1, kDone = 2, kGone = 4, kCancel = 8;
constexpr int kRejoins = 3;                       // a short loss of signal is repaired here; then the link is reported down
constexpr uint16_t kMostFound = 40;

class Radio final : public platform::Wifi {
 public:
  std::vector<platform::Network> scan() override {
    std::vector<platform::Network> found;
    if (!on()) return found;
    xEventGroupClearBits(bits_, kScanned | kCancel);
    if (esp_wifi_scan_start(nullptr, false) != ESP_OK) return found;
    if (wait(kScanned, kScanLimitMs) != kScanned) {
      esp_wifi_scan_stop();
      esp_wifi_clear_ap_list();
      return found;
    }
    uint16_t n = kMostFound;
    std::vector<wifi_ap_record_t> records(n);
    if (esp_wifi_scan_get_ap_records(&n, records.data()) != ESP_OK) n = 0;
    records.resize(n);
    std::sort(records.begin(), records.end(), [](const auto& a, const auto& b) { return a.rssi > b.rssi; });
    for (const auto& r : records) {
      std::string name(reinterpret_cast<const char*>(r.ssid));
      if (name.empty() || std::any_of(found.begin(), found.end(), [&](const auto& f) { return f.name == name; })) continue;
      found.push_back({std::move(name), r.rssi, r.authmode == WIFI_AUTH_OPEN});
    }
    return found;
  }

  platform::Join join(const std::string& name, const std::string& password) override {
    const int64_t until = clock().ms() + kJoinLimitMs;
    wifi_config_t c = {};
    if (name.empty() || name.size() > sizeof c.sta.ssid || password.size() >= sizeof c.sta.password || !on())
      return platform::Join::Error;
    std::memcpy(c.sta.ssid, name.data(), name.size());
    std::memcpy(c.sta.password, password.data(), password.size());
    c.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    c.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    // With a password, never join an unprotected network that only carries the same name.
    c.sta.threshold.authmode = password.empty() ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA_PSK;
    c.sta.pmf_cfg.capable = true;
    disconnect();
    if (esp_wifi_set_config(WIFI_IF_STA, &c) != ESP_OK) return platform::Join::Error;
    {
      platform::Lock l(*lock_);
      attempt_ = {};
      state_ = State::Joining;
      link_ = {};
      link_.name = name;
      xEventGroupClearBits(bits_, kDone | kCancel);
    }
    if (cancelled_) return disconnect(), platform::Join::Cancelled;     // it came before the bit was cleared
    const bool started = esp_wifi_connect() == ESP_OK;
    const EventBits_t got = started ? wait(kDone, until - clock().ms()) : 0;
    platform::Join result;
    {
      platform::Lock l(*lock_);
      if (state_ == State::Joined) return platform::Join::Ok;
      result = !started ? platform::Join::Error : got & kCancel ? platform::Join::Cancelled
               : got & kDone ? attempt_.result() : attempt_.late();
    }
    disconnect();
    return result;
  }

  void cancel() override { cancelled_ = true; if (bits_) xEventGroupSetBits(bits_, kCancel); }
  void expect() override { cancelled_ = false; }
  void leave() override {
    if (!running_) return;
    disconnect();
    onInternalStack([] { esp_wifi_stop(); });
    running_ = false;
  }
  platform::Link link() override {
    platform::Lock l(*lock_);
    platform::Link k = link_;
    if (state_ != State::Joined) return {};
    wifi_ap_record_t r;
    if (esp_wifi_sta_get_ap_info(&r) == ESP_OK) k.rssi = r.rssi;
    return k;
  }
  bool networkTime(int64_t& utc) override {
    esp_sntp_config_t c = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    if (esp_netif_sntp_init(&c) != ESP_OK) return false;
    const bool ok = esp_netif_sntp_sync_wait(pdMS_TO_TICKS(kTimeLimitMs)) == ESP_OK;
    if (ok) utc = ::time(nullptr);
    esp_netif_sntp_deinit();
    return ok;
  }

 private:
  enum class State : uint8_t { Off, Joining, Joined };

  bool on() {
    if (running_) return true;
    bool ok = true;
    onInternalStack([&] {                         // reads and writes radio calibration in flash
      if (!bits_) {
        bits_ = xEventGroupCreate();
        esp_netif_init();
        esp_event_loop_create_default();
        esp_netif_create_default_wifi_sta();
        esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, event, this);
        esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, event, this);
      }
      if (!ready_) {
        wifi_init_config_t c = WIFI_INIT_CONFIG_DEFAULT();
        c.nvs_enable = 0;                         // networks are kept by the application only
        ready_ = esp_wifi_init(&c) == ESP_OK && esp_wifi_set_storage(WIFI_STORAGE_RAM) == ESP_OK &&
                 esp_wifi_set_mode(WIFI_MODE_STA) == ESP_OK;
      }
      ok = ready_ && esp_wifi_start() == ESP_OK;
      if (ok) esp_wifi_set_ps(WIFI_PS_MIN_MODEM);  // required while Bluetooth shares the radio
    });
    if (!ok) log("[Wifi] radio does not start");
    return running_ = ok;
  }
  EventBits_t wait(EventBits_t what, int64_t ms) {
    return xEventGroupWaitBits(bits_, what | kCancel, pdFALSE, pdFALSE, pdMS_TO_TICKS(std::max<int64_t>(ms, 0))) & (what | kCancel);
  }
  void disconnect() {
    State was;
    {
      platform::Lock l(*lock_);
      was = std::exchange(state_, State::Off);
      link_ = {};
      xEventGroupClearBits(bits_, kGone);
    }
    if (was != State::Off && esp_wifi_disconnect() == ESP_OK)
      xEventGroupWaitBits(bits_, kGone, pdFALSE, pdFALSE, pdMS_TO_TICKS(500));
  }
  static void event(void* self, esp_event_base_t base, int32_t id, void* data) {
    static_cast<Radio*>(self)->handle(base, id, data);
  }
  void handle(esp_event_base_t base, int32_t id, void* data) {
    platform::Lock l(*lock_);
    if (base == IP_EVENT) {
      if (state_ == State::Off) return;
      char text[16];
      esp_ip4addr_ntoa(&static_cast<ip_event_got_ip_t*>(data)->ip_info.ip, text, sizeof text);
      link_.address = text;
      link_.up = true;
      state_ = State::Joined;
      rejoins_ = 0;
      xEventGroupSetBits(bits_, kDone);
    } else if (id == WIFI_EVENT_SCAN_DONE) {
      xEventGroupSetBits(bits_, kScanned);
    } else if (id == WIFI_EVENT_STA_CONNECTED) {
      attempt_.linked();
    } else if (id == WIFI_EVENT_STA_DISCONNECTED) {
      const int reason = static_cast<wifi_event_sta_disconnected_t*>(data)->reason;
      if (state_ == State::Off) {
        xEventGroupSetBits(bits_, kGone);
      } else if (state_ == State::Joining) {
        if (attempt_.failed(reason) && esp_wifi_connect() == ESP_OK) return;
        xEventGroupSetBits(bits_, kDone);
      } else {
        link_.up = false;
        if (rejoins_++ < kRejoins && esp_wifi_connect() == ESP_OK) return;
        state_ = State::Off;
        link_ = {};
      }
    }
  }

  std::unique_ptr<platform::Mutex> lock_ = tasks().mutex();
  EventGroupHandle_t bits_ = nullptr;
  std::atomic<bool> cancelled_{false};
  bool ready_ = false, running_ = false;
  State state_ = State::Off;
  int rejoins_ = 0;
  JoinAttempt attempt_;
  platform::Link link_;
};
}  // namespace

platform::Wifi& wifi() {
  static Radio r;
  return r;
}

}  // namespace w154
