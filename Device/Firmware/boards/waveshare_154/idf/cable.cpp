// The USB port as a line of text in both directions. A release image listens for what app/cable.cpp allows; a development
// image adds its console (dev_console.cpp).
#include "boards/waveshare_154/idf/parts.h"
#include "boards/waveshare_154/logic/lines.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "freertos/FreeRTOS.h"
#include "platform/start.h"

namespace w154 {
namespace {
// The driver takes a message in one piece. ESP-IDF's own way through write() takes a lock for each byte: 10,000 times for a
// picture, which took 170 ms and slowed the presses being measured (seen on a real board, 2026-12-25).
void output(const std::string& s) {               // from any task: a line that finds no room is dropped, nobody waits for it
  if (usb_serial_jtag_is_connected()) usb_serial_jtag_write_bytes(s.data(), s.size(), pdMS_TO_TICKS(2));
}
}  // namespace

bool beginUsb(size_t room) {
  usb_serial_jtag_driver_config_t c = {.tx_buffer_size = uint32_t(room), .rx_buffer_size = 1024};
  if (usb_serial_jtag_driver_install(&c) != ESP_OK) return false;
  usb_serial_jtag_vfs_use_driver();
  g_output = output;
  return true;
}

void serveUsb(const std::function<std::string(std::string_view)>& answer) {
  LineReader reader;
  std::string line;
  for (;;) {
    char c;
    if (usb_serial_jtag_read_bytes(&c, 1, portMAX_DELAY) != 1 || !reader.add(c, line)) continue;
    const std::string said = answer(line);
    if (said.empty()) continue;
    const std::string whole = said + '\n';
    usb_serial_jtag_write_bytes(whole.data(), whole.size(), pdMS_TO_TICKS(1000));   // somebody asked, so somebody reads
  }
}
}  // namespace w154

void platform::startCable(std::function<std::string(std::string_view)> handler) {
  if (!w154::beginUsb(1024)) return w154::log("[Cable] does not start");
  w154::tasks().start("cable", Priority::Low, 6144, [handler = std::move(handler)] { w154::serveUsb(handler); });
}
