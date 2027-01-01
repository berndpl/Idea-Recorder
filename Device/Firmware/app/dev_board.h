// A board around the real one, for development images and the simulator: device checks (tools/device_checks.py) can
// give it a known sound, a battery level, a time, a network, a stand-in server or a fault. Release images leave it out.
#pragma once
#include <atomic>
#include <map>

#include "app/app.h"

namespace app {

class DevBoard final : public platform::Board, private Console {
 public:
  // Everything not asked for goes straight to `real`. Commands arrive over `port`, the application gets the rest.
  DevBoard(platform::Board& real, Console& port);
  Console& console() { return *this; }

  platform::Clock& clock() override { return real_.clock(); }
  platform::Tasks& tasks() override { return real_.tasks(); }
  platform::Panel& panel() override { return panel_; }
  platform::Buttons& buttons() override { return real_.buttons(); }
  platform::Light& light() override { return real_.light(); }
  platform::Audio& audio() override { return audio_; }
  platform::Card& card() override { return real_.card(); }
  bool supportsDiskMode() const override { return real_.supportsDiskMode(); }
  void restartInDiskMode(bool german, uint8_t turn) override { real_.restartInDiskMode(german, turn); }
  platform::Store& store() override { return real_.store(); }
  platform::Power& power() override { return power_; }
  platform::Wifi& wifi() override { return real_.wifi(); }
  platform::Net& net() override { return net_; }
  platform::Bluetooth& bluetooth() override { return real_.bluetooth(); }
  platform::MemoryState memory() override { return real_.memory(); }
  uint32_t random() override { return real_.random(); }
  void* allocate(size_t bytes) override { return real_.allocate(bytes); }
  void keep(std::shared_ptr<void> p) override { real_.keep(std::move(p)); }
  void log(std::string_view line) override { real_.log(line); }

  static const char* help();

 private:
  // SIGNAL: each sample is the one before plus 1, so that a missing sample can be seen in the recording. The real
  // microphone keeps the time.
  struct Audio final : platform::Audio {
    explicit Audio(platform::Board& b) : real(b) {}
    bool openOutput(int rate) override { return real.audio().openOutput(rate); }
    size_t write(const int16_t* s, size_t n) override { return real.audio().write(s, n); }
    void drain() override { real.audio().drain(); }
    void closeOutput() override { real.audio().closeOutput(); }
    bool openInput() override { at = 0; return real.audio().openInput(); }
    size_t read(int16_t* s, size_t n) override;
    uint32_t lost() override { return real.audio().lost(); }
    void closeInput() override { real.audio().closeInput(); }
    platform::Board& real;
    std::atomic<bool> counting{false};
    uint32_t at = 0;
  };
  struct Panel final : platform::Panel {
    explicit Panel(platform::Board& b) : real(b) {}
    bool show(const gfx::Canvas& c, platform::Refresh kind) override;
    void sleep() override { real.panel().sleep(); }
    platform::Board& real;
    std::atomic<bool> busy{false};
    bool failed = false;
  };
  struct Power final : platform::Power {
    explicit Power(platform::Board& b) : real(b) {}
    platform::Wake wake() override { return real.power().wake(); }
    platform::PowerState read() override;
    [[noreturn]] void sleep(int64_t seconds) override { for (;;) real.power().sleep(seconds); }
    [[noreturn]] void restart() override { for (;;) real.power().restart(); }
    std::string missing() override { return real.power().missing(); }
    platform::Board& real;
    std::atomic<int> millivolts{0};                  // 0: as measured
  };
  struct Net final : platform::Net {
    explicit Net(platform::Board& b) : real(b), lock(b.tasks().mutex()) {}
    std::unique_ptr<platform::Stream> connect(const std::string& host, int port, bool encrypted, int64_t limitMs) override;
    std::unique_ptr<platform::Listener> listen(int port) override { return real.net().listen(port); }
    bool announce(const std::string& instance, int port) override { return real.net().announce(instance, port); }
    void hush() override { real.net().hush(); }
    platform::Board& real;
    std::unique_ptr<platform::Mutex> lock;
    std::map<std::string, std::pair<std::string, int>> stand;   // a name, and the test server that answers for it
  };

  void attach(std::function<std::string(std::string_view)> handler) override;
  bool obey(std::string_view line, std::string& answer);

  platform::Board& real_;
  Console& port_;
  Audio audio_;
  Panel panel_;
  Power power_;
  Net net_;
};

}  // namespace app
