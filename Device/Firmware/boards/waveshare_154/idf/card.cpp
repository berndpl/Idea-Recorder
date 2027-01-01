#include <algorithm>
#include <cstdio>
#include <cstring>

#include "boards/waveshare_154/facts.h"
#include "boards/waveshare_154/idf/parts.h"
#include "boards/waveshare_154/idf/sd_card.h"
#include "driver/sdmmc_host.h"
#include "esp_attr.h"
#include "esp_memory_utils.h"
#include "sd_protocol_defs.h"

namespace w154 {
namespace {
// Buffers in external memory pass through here, because the card's DMA wants aligned internal memory. 4 KB is one
// flash page of most cards.
constexpr uint32_t kBounce = 8;
DMA_ATTR uint8_t g_bounce[kBounce * platform::kSector];

class SdCard final : public platform::Card {
 public:
  sdmmc_card_t* openForUsb() {
    platform::CardInfo info;
    return open(info) ? &card_ : nullptr;
  }
  bool open(platform::CardInfo& info) override {
    platform::Lock l(*lock_);
    shut();
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.flags = SDMMC_HOST_FLAG_1BIT | SDMMC_HOST_FLAG_DEINIT_ARG;
    host.max_freq_khz = kCardKhz;
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.clk = gpio_num_t(pin::kCardClock);
    slot.cmd = gpio_num_t(pin::kCardCommand);
    slot.d0 = gpio_num_t(pin::kCardData);
    slot.d1 = slot.d2 = slot.d3 = GPIO_NUM_NC;                  // D3 has no pin: SPI mode is impossible here (10)
    slot.width = 1;
    if (sdmmc_host_init() != ESP_OK) return false;
    host_ = true;
    if (sdmmc_host_init_slot(host.slot, &slot) != ESP_OK) return shut();
    for (int i = 0; i < kCardTries && !ready_; i++) {
      if (i) tasks().sleep(20);                                 // its power cannot be switched; each try sends the start clocks again
      ready_ = sdmmc_card_init(&host, &card_) == ESP_OK && card_.csd.sector_size == platform::kSector;
    }
    if (!ready_) return shut();
    info.bytes = uint64_t(card_.csd.capacity) * platform::kSector;
    info.readOnly = false;                                      // the lock switch is not connected: only a failed write shows it
    std::snprintf(info.type, sizeof info.type, "%s", card_.ocr & SD_OCR_SDHC_CAP ? "SDHC/XC" : "SDSC");
    return true;
  }
  void close() override {
    platform::Lock l(*lock_);
    shut();
  }
  bool read(uint32_t sector, uint8_t* data, uint32_t count) override {
    return move(sector, count, [&](uint32_t at, uint32_t n) {
      if (direct(data)) return sdmmc_read_sectors(&card_, data + at * platform::kSector, sector + at, n);
      const esp_err_t e = sdmmc_read_sectors(&card_, g_bounce, sector + at, n);
      if (e == ESP_OK) std::memcpy(data + at * platform::kSector, g_bounce, n * platform::kSector);
      return e;
    }, direct(data));
  }
  bool write(uint32_t sector, const uint8_t* data, uint32_t count) override {
    return move(sector, count, [&](uint32_t at, uint32_t n) {
      if (direct(data)) return sdmmc_write_sectors(&card_, data + at * platform::kSector, sector + at, n);
      std::memcpy(g_bounce, data + at * platform::kSector, n * platform::kSector);
      return sdmmc_write_sectors(&card_, g_bounce, sector + at, n);
    }, direct(data));
  }
  // The driver ends every write only when the card reports that it is done; this asks once more whether it is well.
  bool flush() override {
    platform::Lock l(*lock_);
    return ready_ && (sdmmc_get_status(&card_) == ESP_OK || lost());
  }

 private:
  static bool direct(const void* p) { return esp_ptr_dma_capable(p) && (uintptr_t(p) & 3) == 0; }
  // Tries each piece up to three times. After that the card counts as gone and every call fails at once until open(),
  // so that nobody waits for a missing card again and again.
  template <class Work> bool move(uint32_t sector, uint32_t count, Work work, bool whole) {
    platform::Lock l(*lock_);
    if (!ready_ || uint64_t(sector) + count > uint64_t(card_.csd.capacity)) return false;
    for (uint32_t at = 0, n; at < count; at += n) {
      n = whole ? std::min<uint32_t>(count, 128) : kBounce;
      n = std::min(n, count - at);
      int tries = kCardTries;
      while (work(at, n) != ESP_OK) if (!--tries) return lost();
    }
    return true;
  }
  bool lost() {
    log("[Card] stopped answering");
    return ready_ = false;
  }
  bool shut() {
    if (host_) sdmmc_host_deinit();
    return host_ = ready_ = false;
  }
  std::unique_ptr<platform::Mutex> lock_ = tasks().mutex();     // the bounce buffer and the bus are shared
  sdmmc_card_t card_ = {};
  bool host_ = false, ready_ = false;
};
SdCard& sdCard() {
  static SdCard c;
  return c;
}
}  // namespace

platform::Card& card() { return sdCard(); }
sdmmc_card_t* openDiskCard() { return sdCard().openForUsb(); }

}  // namespace w154
