#include "boards/waveshare_154/idf/parts.h"
#include "boards/waveshare_154/idf/sd_card.h"
#include "core/text/text.h"
#include "esp_attr.h"
#include "esp_system.h"
#include "tinyusb_default_config.h"  // Espressif esp_tinyusb
#include "tinyusb_msc.h"

namespace w154 {
namespace {
constexpr uint32_t kEnglish = 0x27a80d63, kGerman = 0xcf06129b;
RTC_NOINIT_ATTR uint32_t g_request;
RTC_NOINIT_ATTR uint8_t g_turn;                    // gfx::Turn of the interface that asked

bool startDisk() {
  auto* card = openDiskCard();
  if (!card) return false;
  tinyusb_msc_driver_config_t driver = {};
  driver.user_flags.auto_mount_off = 1;
  tinyusb_msc_storage_config_t storage = {};
  storage.medium.card = card;
  storage.fat_fs.do_not_format = true;
  storage.mount_point = TINYUSB_MSC_STORAGE_MOUNT_USB;
  tinyusb_config_t usb = TINYUSB_DEFAULT_CONFIG();
  return tinyusb_msc_install_driver(&driver) == ESP_OK &&
         tinyusb_msc_new_storage_sdmmc(&storage, nullptr) == ESP_OK &&
         tinyusb_driver_install(&usb) == ESP_OK;
}

void show(platform::Board& board, bool german, bool ready, gfx::Turn turn) {
  static gfx::Canvas canvas, turned;
  canvas.clear();
  canvas.text(10, 28, german ? "USB-Disk" : "USB Disk", font::title_m, gfx::Ink::Black);
  const std::string_view body = ready
    ? (german ? "Am Computer auswerfen. Dann untere Taste halten und loslassen."
              : "Eject on the computer. Then hold the lower button and let go.")
    : (german ? "Karte nicht lesbar. Untere Taste halten und loslassen."
              : "Card unavailable. Hold the lower button and let go.");
  int y = 70;
  for (const auto& line : text::wrap(body, font::barlow_m, 180)) {
    canvas.text(10, y, body.substr(line.start, line.length), font::barlow_m, gfx::Ink::Black);
    y += 23;
  }
  gfx::rotate(canvas, turn, turned);
  board.panel().show(turned, platform::Refresh::Full);
}
}  // namespace

[[noreturn]] void restartInDiskMode(bool german, uint8_t turn) {
  g_request = german ? kGerman : kEnglish;
  g_turn = turn;
  power().restart();
  esp_restart();
}

bool diskModeRequested() {
  return esp_reset_reason() == ESP_RST_SW && (g_request == kEnglish || g_request == kGerman);
}

void runRequestedDiskMode(platform::Board& board) {
  const bool requested = diskModeRequested();
  const uint32_t request = g_request;
  const gfx::Turn turn = g_turn <= uint8_t(gfx::Turn::Half) ? gfx::Turn(g_turn) : gfx::Turn::Half;
  g_request = 0;
  if (!requested) return;

  const bool ready = startDisk();
  show(board, request == kGerman, ready, turn);
  // "Lower" as the Recorder is held: turned to Down, that is the board's upper button.
  const bool lowerInHandIsBoardLower = turn != gfx::Turn::Half;
  for (platform::ButtonEdge edge; board.buttons().poll(edge);) {}
  int64_t pressed = -1;
  bool held = false;
  for (;;) {
    for (platform::ButtonEdge edge; board.buttons().poll(edge);) {
      if (edge.lower != lowerInHandIsBoardLower) continue;
      if (edge.down) pressed = board.clock().ms();
      else if (held) {                             // on release: the board's upper button is a start-mode pin
        if (ready) tinyusb_driver_uninstall();
        board.card().flush();
        board.power().restart();
      } else pressed = -1;
    }
    if (pressed >= 0 && board.clock().ms() - pressed >= 900) held = true;
    board.tasks().sleep(20);
  }
}
}  // namespace w154
