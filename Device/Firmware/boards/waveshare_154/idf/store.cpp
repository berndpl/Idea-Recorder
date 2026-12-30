// Settings, networks and the key, in their own flash partition ("settings"), so that nothing else writes there.
//
// Removing: ESP-IDF 6.1.1 overwrites an entry with zeros when it is erased or replaced, if the handle was opened with
// NVS_READWRITE_PURGE (components/nvs_flash/src/nvs_page.cpp, eraseEntryAndSpan and purgeEntryRange). It returns an
// error if that write fails, so `remove` returning true means the bytes are gone. A power cut between marking and
// overwriting leaves the bytes; nvs_purge_all at the next start removes them.
//
// Not encrypted (spec W-4, Q14): someone who holds the board can read this partition over USB. See docs/MEMORY.md.
#include "boards/waveshare_154/idf/parts.h"
#include "nvs.h"
#include "nvs_flash.h"

namespace w154 {
namespace {
constexpr char kPartition[] = "settings", kSpace[] = "recorder";
nvs_handle_t g_nvs;
bool g_open;

bool open() {
  g_open = nvs_open_from_partition(kPartition, kSpace, NVS_READWRITE_PURGE, &g_nvs) == ESP_OK;
  return g_open;
}

class FlashStore final : public platform::Store {
 public:
  bool get(const char* key, std::string& value) override {
    bool ok = false;
    onInternalStack([&] {
      size_t size = 0;
      if (!g_open || nvs_get_blob(g_nvs, key, nullptr, &size) != ESP_OK) return;
      std::string v(size, '\0');
      ok = nvs_get_blob(g_nvs, key, v.data(), &size) == ESP_OK;
      if (ok) value = std::move(v);
    });
    return ok;
  }
  // NVS writes the new value first and drops the old one after it, so a power cut leaves one of the two.
  bool set(const char* key, std::string_view value) override {
    return run([&] { return nvs_set_blob(g_nvs, key, value.data() ? value.data() : "", value.size()); });
  }
  bool remove(const char* key) override {
    return run([&] {
      const esp_err_t e = nvs_erase_key(g_nvs, key);
      return e == ESP_ERR_NVS_NOT_FOUND ? ESP_OK : e;
    });
  }
  bool eraseAll() override {
    bool ok = false;
    onInternalStack([&] {
      if (g_open) nvs_close(g_nvs);
      g_open = false;
      nvs_flash_deinit_partition(kPartition);
      ok = nvs_flash_erase_partition(kPartition) == ESP_OK && nvs_flash_init_partition(kPartition) == ESP_OK && open();
    });
    return ok;
  }

 private:
  template <class Work> bool run(Work work) {
    bool ok = false;
    onInternalStack([&] { ok = g_open && work() == ESP_OK && nvs_commit(g_nvs) == ESP_OK; });
    if (!ok) log("[Settings] could not be written");
    return ok;
  }
};
}  // namespace

platform::Store& store() {
  static FlashStore s;
  return s;
}

bool beginStore() {
  esp_err_t e = nvs_flash_init_partition(kPartition);
  if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {   // damaged, or written by other firmware
    nvs_flash_erase_partition(kPartition);
    e = nvs_flash_init_partition(kPartition);
  }
  const bool ok = e == ESP_OK && open();
  if (ok) nvs_purge_all(g_nvs);
  // ESP-IDF's own partition: Bluetooth pairings and radio calibration.
  e = nvs_flash_init();
  if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    nvs_flash_erase();
    e = nvs_flash_init();
  }
  return ok && e == ESP_OK;
}

}  // namespace w154
