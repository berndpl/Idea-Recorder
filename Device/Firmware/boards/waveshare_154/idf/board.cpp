// The reference board: Waveshare ESP32-S3-ePaper-1.54, version V2.
#include "platform/start.h"

#include <unistd.h>

#include <cstdio>

#include "boards/waveshare_154/idf/parts.h"
#include "boards/waveshare_154/logic/lines.h"
#include "esp_heap_caps.h"
#include "esp_random.h"
#include "platform/build.h"

namespace w154 {
namespace {
class ReferenceBoard final : public platform::Board {
 public:
  platform::Clock& clock() override { return w154::clock(); }
  platform::Tasks& tasks() override { return w154::tasks(); }
  platform::Panel& panel() override { return w154::panel(); }
  platform::Buttons& buttons() override { return w154::buttons(); }
  platform::Light& light() override { return w154::light(); }
  platform::Audio& audio() override { return w154::audio(); }
  platform::Card& card() override { return w154::card(); }
  bool supportsDiskMode() const override { return true; }
  void restartInDiskMode(bool german, uint8_t turn) override { w154::restartInDiskMode(german, turn); }
  platform::Store& store() override { return w154::store(); }
  platform::Power& power() override { return w154::power(); }
  platform::Wifi& wifi() override { return w154::wifi(); }
  platform::Net& net() override { return w154::net(); }
  platform::Bluetooth& bluetooth() override { return w154::bluetooth(); }
  platform::MemoryState memory() override {
    constexpr uint32_t internal = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT, dma = MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA;
    platform::MemoryState m;
    int i = 0;
    for (uint32_t caps : {internal, dma}) {
      m.values[i++] = heap_caps_get_free_size(caps);
      m.values[i++] = heap_caps_get_largest_free_block(caps);
      m.values[i++] = heap_caps_get_minimum_free_size(caps);
    }
    m.values[i] = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    return m;
  }
  uint32_t random() override { return esp_random(); }
  void* allocate(size_t bytes) override { return heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
  void log(std::string_view line) override { w154::log(line); }
};

std::string g_report;                             // development image: for a computer that connects later (R-DEV-1)

void report(const char* part, bool ok, int64_t since) {
  char line[64];
  std::snprintf(line, sizeof line, "[Start] %s %s %d ms", part, ok ? "ok" : "SILENT", int(clock().ms() - since));
  log(line);
  if constexpr (platform::developmentBuild()) g_report += line, g_report += '\n';
}
}  // namespace

// In a release image only the category is printed, whatever a caller passes (spec 6.6).
void log(std::string_view line) {
  if (!platform::developmentBuild()) line = category(line);
  if (!line.empty()) print(line);
}

// Past stdio, which hands on 128 bytes at a time: the lines of two tasks got mixed on a real board (2026-12-24). The USB
// driver keeps one write() together. Without a listening computer it gives up after a moment and drops the rest.
// The console of a development image brings a faster way, and sets it here.
void (*g_output)(const std::string&) = nullptr;
void print(std::string_view text) {
  std::string whole(text);
  if (whole.empty() || whole.back() != '\n') whole += '\n';
  if (g_output) return g_output(whole);
  ::write(STDOUT_FILENO, whole.data(), whole.size());
}

const std::string& startReport() { return g_report; }

namespace {
platform::Board& start() {
  static ReferenceBoard board;
  if (beginStart()) minimalState();
  const auto step = [](const char* part, auto&& work) {
    const int64_t since = clock().ms();
    report(part, work(), since);
  };
  step("battery hold", [] { return true; });       // reaching this line is the proof, on battery at least
  step("tasks", [] { beginTasks(); return true; });
  step("buttons", [] { beginButtons(); return true; });
  step("buses", beginBuses);
  step("clock", beginClock);
  step("settings", beginStore);
  step("battery", beginPower);
  step("sound", beginAudio);
  step("screen", [] { return beginPanel(); });
  step("memory", [] { return power().missing().empty(); });
  return board;
}
}  // namespace
}  // namespace w154

platform::Board& platform::startBoard() { return w154::start(); }
