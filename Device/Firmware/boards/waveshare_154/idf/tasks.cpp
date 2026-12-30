#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <iterator>
#include <string>
#include <utility>

#include "boards/waveshare_154/idf/parts.h"
#include "esp_cpu.h"
#include "esp_heap_caps.h"
#include "esp_memory_utils.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "platform/build.h"

namespace w154 {
namespace {
// Core 0 runs Wi-Fi, Bluetooth and everything that talks to them; core 1 runs what a person notices.
// Priorities stay below the drivers' own tasks (Wi-Fi 23, Bluetooth 21, network 18).
struct Place { UBaseType_t priority; BaseType_t core; };
constexpr Place kPlaces[] = {{3, 0}, {5, 1}, {8, 1}, {15, 1}};     // Low, Normal, High, Audio
// Network tasks with room for encryption need big stacks and no speed: those go to external memory. So does the MP3
// decoder of the radio, whose stack would take a tenth of the internal memory.
constexpr size_t kBigStack = 6144, kHugeStack = 16384;

class BinarySignal final : public platform::Signal {
 public:
  ~BinarySignal() override { vSemaphoreDelete(s_); }
  void set() override { xSemaphoreGive(s_); }
  bool wait(int64_t ms) override {
    // Below zero: no limit. Above a day the tick arithmetic would overflow; waking once a day early does no harm.
    const TickType_t ticks = ms < 0 ? portMAX_DELAY : ms == 0 ? 0 : pdMS_TO_TICKS(std::min<int64_t>(ms, 86400000)) + 1;
    return xSemaphoreTake(s_, ticks) == pdTRUE;
  }
 private:
  SemaphoreHandle_t s_ = xSemaphoreCreateBinary();
};
class PriorityMutex final : public platform::Mutex {
 public:
  ~PriorityMutex() override { vSemaphoreDelete(s_); }
  void lock() override { xSemaphoreTake(s_, portMAX_DELAY); }
  void unlock() override { xSemaphoreGive(s_); }
 private:
  SemaphoreHandle_t s_ = xSemaphoreCreateMutex();
};

void body(void* p) {
  (*static_cast<std::function<void()>*>(p))();
  vTaskSuspend(nullptr);                                           // tasks live until power-off
}

// Development image: what stackReport() looks at. Tasks start one after the other, and never end.
struct Known { const char* name; TaskHandle_t task; size_t size; };
Known g_tasks[24];
std::atomic<size_t> g_known{0};

class FreeRtosTasks final : public platform::Tasks {
 public:
  void start(const char* name, platform::Priority p, size_t stack, std::function<void()> work) override {
    const Place& at = kPlaces[int(p)];
    const bool outside = stack >= (p == platform::Priority::Low ? kBigStack : kHugeStack);
    TaskHandle_t task = nullptr;
    if (xTaskCreatePinnedToCoreWithCaps(body, name, stack, new std::function<void()>(std::move(work)), at.priority,
                                        &task, at.core, (outside ? MALLOC_CAP_SPIRAM : MALLOC_CAP_INTERNAL) | MALLOC_CAP_8BIT) != pdPASS)
      abort();                                                     // all tasks start with the program: a planning error
    if constexpr (platform::developmentBuild())
      if (g_known < std::size(g_tasks)) g_tasks[g_known++] = {name, task, stack};
  }
  std::unique_ptr<platform::Signal> signal() override { return std::make_unique<BinarySignal>(); }
  std::unique_ptr<platform::Mutex> mutex() override { return std::make_unique<PriorityMutex>(); }
  void sleep(int64_t ms) override { vTaskDelay(ms <= 0 ? 1 : pdMS_TO_TICKS(ms) + 1); }
};

SemaphoreHandle_t g_turn, g_given, g_done;
const std::function<void()>* g_work;
}  // namespace

platform::Tasks& tasks() {
  static FreeRtosTasks t;
  return t;
}

// The least each stack ever had left since the start, "name=free/size", or "name=free" for tasks of ESP-IDF.
std::string stackReport() {
  std::string s = "[Stacks]";
  for (size_t i = 0; i < g_known; i++)
    s += std::string(" ") + g_tasks[i].name + "=" + std::to_string(uxTaskGetStackHighWaterMark(g_tasks[i].task)) + "/" + std::to_string(g_tasks[i].size);
  for (const char* name : {"esp_timer", "sys_evt", "tiT", "mdns", "nimble_host", "btController", "ipc0", "ipc1", "IDLE0", "IDLE1"})
    if (const TaskHandle_t t = xTaskGetHandle(name)) s += std::string(" idf_") + name + "=" + std::to_string(uxTaskGetStackHighWaterMark(t));
  return s + " end=1";
}

void beginTasks() {
  g_turn = xSemaphoreCreateMutex();
  g_given = xSemaphoreCreateBinary();
  g_done = xSemaphoreCreateBinary();
  tasks().start("flash", platform::Priority::Normal, 4096, [] {
    for (;;) {
      xSemaphoreTake(g_given, portMAX_DELAY);
      (*g_work)();
      xSemaphoreGive(g_done);
    }
  });
}

void onInternalStack(const std::function<void()>& work) {
  if (esp_ptr_internal(esp_cpu_get_sp())) return work();
  xSemaphoreTake(g_turn, portMAX_DELAY);
  g_work = &work;
  xSemaphoreGive(g_given);
  xSemaphoreTake(g_done, portMAX_DELAY);
  xSemaphoreGive(g_turn);
}

}  // namespace w154
