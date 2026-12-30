// The layer that calls ESP-IDF, with the stand-in of fake_idf.h (rubric S7-03, S7-04). Every number below is written out
// from docs/HARDWARE-FACTS.md and not taken from facts.h, so that a slip in facts.h shows as well.
#include <algorithm>
#include <numeric>

#include "boards/waveshare_154/idf/parts.h"
#include "tests/check.h"
#include "tests/glue/fake_idf.h"

namespace {
std::vector<std::string> g_log;
std::vector<std::pair<const uint8_t*, size_t>> g_external;    // buffers in external memory, which no DMA reaches

struct NoLock final : platform::Mutex { void lock() override {} void unlock() override {} };
struct FakeTasks final : platform::Tasks {
  std::map<std::string, std::function<void()>> bodies;
  void start(const char* name, platform::Priority, size_t, std::function<void()> body) override { bodies[name] = std::move(body); }
  std::unique_ptr<platform::Signal> signal() override { return nullptr; }
  std::unique_ptr<platform::Mutex> mutex() override { return std::make_unique<NoLock>(); }
  void sleep(int64_t ms) override { fake::s().now += ms; fake::note("pause %d", int(ms)); }
} g_tasks;
struct FakeWifi final : platform::Wifi {
  std::vector<platform::Network> scan() override { return {}; }
  platform::Join join(const std::string&, const std::string&) override { return platform::Join::Error; }
  void cancel() override {}
  void expect() override {}
  void leave() override { fake::note("wifi off"); }
  platform::Link link() override { return {}; }
  bool networkTime(int64_t&) override { return false; }
} g_wifi;
struct FakeNet final : platform::Net {
  std::unique_ptr<platform::Stream> connect(const std::string&, int, bool, int64_t) override { return nullptr; }
  std::unique_ptr<platform::Listener> listen(int) override { return nullptr; }
  bool announce(const std::string&, int) override { return false; }
  void hush() override { fake::note("net off"); }
} g_net;
}  // namespace

extern "C" void ble_store_config_init(void) {}
bool fake::internal(const void* p) {
  for (auto [from, size] : g_external) if (p >= from && p < from + size) return false;
  return true;
}
namespace w154 {
platform::Tasks& tasks() { return g_tasks; }
platform::Wifi& wifi() { return g_wifi; }
platform::Net& net() { return g_net; }
void onInternalStack(const std::function<void()>& work) { work(); }
void log(std::string_view line) { g_log.emplace_back(line); }
void (*g_output)(const std::string&) = nullptr;
}  // namespace w154

namespace {
// A board after switching on. The driver objects are single ones, so each test starts what it needs again.
void fresh() {
  fake::s() = {};
  fake::s().i2c[0x18] = {{0xFD, 0x83}, {0xFE, 0x11}};
  fake::s().pins[8].outside = false;                       // the panel is not busy
  g_external.clear(), g_log.clear(), fakeSent.clear();
}
int at(const std::string& what, int from = 0) {
  const auto& t = fake::s().trace;
  for (size_t i = size_t(std::max(from, 0)); i < t.size(); i++) if (t[i] == what) return int(i);
  return -1;
}
int count(const std::string& what) { return int(std::count(fake::s().trace.begin(), fake::s().trace.end(), what)); }
// A pin that becomes an output must already have its level, or it shows the wrong one for a moment (5.1, point 6).
void levelsBeforeOutputs() {
  std::map<std::string, bool> set;
  for (const std::string& line : fake::s().trace) {
    const std::string pin = line.substr(line.find(' ') + 1, line.rfind(' ') - line.find(' ') - 1);
    if (line.rfind("level ", 0) == 0) set[pin] = true;
    if (line.rfind("output ", 0) == 0 && !set[pin]) check::failures()++, std::printf("  GPIO%s is an output before its level is set\n", pin.c_str());
  }
}
}  // namespace

TEST(S7_03_panel_bus) {
  fresh();
  CHECK(w154::beginBuses());
  CHECK_EQ(fakeSpi.mosi_io_num, 13);
  CHECK_EQ(fakeSpi.sclk_io_num, 12);
  CHECK_EQ(fakeSpi.miso_io_num, -1);
  CHECK_EQ(int(fakePanel.mode), 0);
  CHECK(fakePanel.clock_speed_hz <= 20000000 && fakePanel.clock_speed_hz >= 4000000);
  CHECK_EQ(fakePanel.spics_io_num, -1);
  CHECK_EQ(fakePanel.flags, 0u);
  // A picture in external memory arrives whole and in order.
  std::vector<uint8_t> picture(5000);
  std::iota(picture.begin(), picture.end(), uint8_t(0));
  g_external = {{picture.data(), picture.size()}};
  w154::bus().spi(picture.data(), picture.size());
  CHECK(fakeSent == std::string(picture.begin(), picture.end()));
}

TEST(S7_03_i2c_bus_and_S7_04_its_errors) {
  fresh();
  CHECK(w154::beginBuses());
  CHECK_EQ(int(fakeI2c.sda_io_num), 47);
  CHECK_EQ(int(fakeI2c.scl_io_num), 48);
  const uint8_t bytes[] = {0x44, 0x08};
  uint8_t back = 0;
  CHECK(w154::bus().i2cWrite(0x18, bytes, 2) && w154::bus().i2cRead(0x18, 0x44, &back, 1) && back == 8);
  CHECK(w154::bus().i2cWrite(0x51, bytes, 2) && fake::s().i2c[0x51][0x44] == 8);
  fake::s().i2cErrors = 2;
  CHECK(!w154::bus().i2cWrite(0x18, bytes, 2) && !w154::bus().i2cRead(0x51, 0, &back, 1));
  CHECK_EQ(fake::s().busResets, 2);                        // a part that stopped in the middle is freed
  CHECK(w154::bus().i2cWrite(0x18, bytes, 2));
}

TEST(S7_03_sound_connections_and_formats) {
  fresh();
  CHECK(w154::beginBuses() && w154::beginAudio());
  for (const FakeChannel* c : {fakeOut, fakeIn}) {
    CHECK_EQ(int(c->std.gpio_cfg.mclk), 14);
    CHECK_EQ(int(c->std.gpio_cfg.bclk), 15);
    CHECK_EQ(int(c->std.gpio_cfg.ws), 38);
    CHECK_EQ(int(c->std.gpio_cfg.dout), 45);               // two outputs on one line if these two were changed over
    CHECK_EQ(int(c->std.gpio_cfg.din), 16);
    CHECK_EQ(int(c->std.gpio_cfg.invert_flags.bclk_inv + c->std.gpio_cfg.invert_flags.ws_inv + c->std.gpio_cfg.invert_flags.mclk_inv), 0);
    CHECK_EQ(c->std.clk_cfg.mclk_multiple, 256);
    CHECK_EQ(c->std.slot_cfg.data_bit_width, 16);
    CHECK(c->std.slot_cfg.bit_shift && !c->std.slot_cfg.ws_pol);
    CHECK_EQ(c->c.role, int(I2S_ROLE_MASTER));
  }
  CHECK_EQ(fakeIn->std.slot_cfg.slot_mask, 1);             // the microphone is on the left
  CHECK_EQ(fakeOut->std.slot_cfg.slot_mask, 3);
  CHECK(fakeOut->c.auto_clear);                            // silence, not the last sound over and over
  CHECK(fakeIn->c.dma_desc_num * fakeIn->c.dma_frame_num >= 3200u);    // 200 ms without a reader
  // Each rate reaches both directions, and the clock runs before the first register is written.
  for (int rate : {16000, 24000}) {
    fake::s().trace.clear();
    CHECK(w154::audio().openOutput(rate));
    CHECK_EQ(int(fakeOut->std.clk_cfg.sample_rate_hz), rate);
    CHECK_EQ(int(fakeIn->std.clk_cfg.sample_rate_hz), rate);
    CHECK_EQ(fakeOut->std.clk_cfg.mclk_multiple, 256);
    const int clock = at("sound out on");
    CHECK(clock >= 0 && at("i2c 18 10") > clock);
    int16_t sound[100] = {};
    CHECK_EQ(int(w154::audio().write(sound, 100)), 100);
    w154::audio().closeOutput();
  }
  CHECK(w154::audio().openInput());
  CHECK_EQ(int(fakeIn->std.clk_cfg.sample_rate_hz), 16000);
  CHECK(fakeIn->on);
  i2s_event_data_t dropped{1024};
  fakeSoundEvents.on_recv_q_ovf(fakeIn, &dropped, nullptr);
  CHECK_EQ(w154::audio().lost(), 512u);
  w154::audio().closeInput();
  CHECK(!fakeIn->on);
  // Off: amplifier first, then the codec's registers, the clock last (9.4).
  fake::s().trace.clear();
  CHECK(w154::audio().openOutput(16000));
  fake::s().trace.clear();
  w154::endAudio();
  CHECK(at("level 46 0") >= 0 && at("level 46 0") < at("i2c 18 32") && at("i2c 18 32") < at("sound out off"));
}

TEST(S7_04_silent_codec) {
  fresh();
  CHECK(w154::beginBuses());
  fake::s().i2c.clear();
  CHECK(!w154::beginAudio());
  fake::s().i2cErrors = 1000;
  CHECK(!w154::audio().openOutput(16000) && !w154::audio().openInput());
  CHECK(!fakeOut->on && !fakeIn->on);
  w154::endAudio();
}

TEST(S7_03_card_connections_and_data) {
  fresh();
  platform::CardInfo info;
  CHECK(w154::card().open(info));
  CHECK_EQ(int(fakeSlot.clk), 39);
  CHECK_EQ(int(fakeSlot.cmd), 41);
  CHECK_EQ(int(fakeSlot.d0), 40);
  CHECK(fakeSlot.d1 == -1 && fakeSlot.d2 == -1 && fakeSlot.d3 == -1);
  CHECK_EQ(int(fakeSlot.width), 1);
  CHECK_EQ(int(fakeHost.flags & (SDMMC_HOST_FLAG_1BIT | SDMMC_HOST_FLAG_4BIT | SDMMC_HOST_FLAG_8BIT | SDMMC_HOST_FLAG_DDR)), int(SDMMC_HOST_FLAG_1BIT));
  CHECK_EQ(fakeHost.max_freq_khz, 20000);
  CHECK_EQ(info.bytes, uint64_t(1000 * 512));
  CHECK(!w154::card().read(990, nullptr, 20) && !w154::card().write(1000, nullptr, 1));    // beyond the end: not asked
  // The same data over both ways: straight, and through internal memory.
  for (bool outside : {false, true}) {
    std::vector<uint8_t> out(300 * 512), in(out.size());
    for (size_t i = 0; i < out.size(); i++) out[i] = uint8_t(i * 7 + i / 512 + outside);
    if (outside) g_external = {{out.data(), out.size()}, {in.data(), in.size()}};
    CHECK(w154::card().write(100, out.data(), 300) && w154::card().read(100, in.data(), 300) && w154::card().flush());
    CHECK(in == out);
  }
  w154::card().close();
  CHECK_EQ(fakeHosts, 0);
}

TEST(S7_04_card_errors_at_start_and_in_use) {
  platform::CardInfo info;
  std::vector<uint8_t> data(20 * 512, 7), back(data.size());
  // At the start: three tries with a pause, then no card.
  fresh();
  fake::s().cardInitErrors = 2;
  CHECK(w154::card().open(info));
  CHECK_EQ(count("card start"), 3);
  CHECK_EQ(count("pause 20"), 2);
  fresh();
  fake::s().cardInitErrors = 1000;
  CHECK(!w154::card().open(info));
  CHECK_EQ(count("card start"), 3);
  CHECK(fake::s().now < 1000);
  CHECK(!w154::card().read(0, back.data(), 1) && !w154::card().write(0, data.data(), 1) && !w154::card().flush());
  CHECK_EQ(fakeHosts, 0);
  fresh();
  fake::s().sectorSize = 1024;
  CHECK(!w154::card().open(info));
  // In use: up to two errors are bridged and leave no garbage, over both ways.
  for (bool outside : {false, true}) {
    fresh();
    CHECK(w154::card().open(info));
    if (outside) g_external = {{data.data(), data.size()}, {back.data(), back.size()}};
    fake::s().cardErrors = 2;
    CHECK(w154::card().write(5, data.data(), 20));
    fake::s().cardErrors = 2;
    CHECK(w154::card().read(5, back.data(), 20) && back == data);
    // Three in a row: the card is gone, once told and without further waiting, until it is opened again.
    fake::s().cardErrors = 3;
    CHECK(!w154::card().read(5, back.data(), 20));
    CHECK_EQ(int(g_log.size()), 1);
    const size_t calls = fake::s().trace.size();
    CHECK(!w154::card().write(5, data.data(), 1) && !w154::card().flush());
    CHECK_EQ(fake::s().trace.size(), calls);
    CHECK(w154::card().open(info) && w154::card().read(5, back.data(), 20) && back == data);
    fake::s().cardStatus = ESP_FAIL;
    CHECK(!w154::card().flush());
  }
}

TEST(S7_03_battery_and_S7_04_its_errors) {
  fresh();
  CHECK(w154::beginPower());
  CHECK_EQ(fakeAdcPin, 4);
  CHECK_EQ(fakeScale.chan + 1, 4);
  CHECK_EQ(fakeScale.atten, fakeChannels[3].atten);
  CHECK_EQ(fakeScale.bitwidth, fakeChannels[3].bitwidth);
  CHECK_EQ(w154::power().read().millivolts, 4000);         // two equal resistors: twice the pin
  fake::s().adcErrors = 12;
  CHECK_EQ(w154::power().read().millivolts, 4000);         // four good readings are enough
  fake::s().adcErrors = 13;
  CHECK_EQ(w154::power().read().millivolts, 0);
  fake::s().adcErrors = 0, fake::s().adcMv = 100;
  CHECK_EQ(w154::power().read().millivolts, 0);            // no battery
  CHECK(!w154::power().read().computer);
  fake::s().usb = true;
  CHECK(w154::power().read().computer);
}

TEST(S7_03_buttons_and_light) {
  fresh();
  fake::s().pins[18].outside = false;                      // held since before the start
  w154::beginButtons();
  CHECK_EQ(count("rtc off 18"), 1);
  CHECK_EQ(count("isr service 1024"), 1);
  platform::ButtonEdge e;
  CHECK(w154::buttons().poll(e) && e.lower && e.down && e.ms == 0);
  CHECK(!w154::buttons().poll(e));
  for (int pin : {0, 18}) {
    fake::Pin& p = fake::s().pins[pin];
    CHECK_EQ(p.interrupts, int(GPIO_INTR_ANYEDGE));
    CHECK(!p.output && p.edge);
    if (!p.edge) return;
    p.outside = true, p.edge(p.arg);
    while (w154::buttons().poll(e)) {}
    fake::s().now += 50, p.outside = false, p.edge(p.arg);
    CHECK(w154::buttons().poll(e) && e.down && e.lower == (pin == 18) && e.ms == fake::s().now);
    fake::s().now += 50, p.outside = true, p.edge(p.arg);
    CHECK(w154::buttons().poll(e) && !e.down && e.lower == (pin == 18) && !w154::buttons().poll(e));
  }
  fake::s().trace.clear();
  w154::light().set(true);
  CHECK(fake::s().pins[3].output && !fake::s().pins[3].level);     // low = on
  w154::light().set(false);
  CHECK(fake::s().pins[3].level);
  levelsBeforeOutputs();
}

TEST(R_PWR_11_battery_hold_is_the_first_step_and_stays) {
  fresh();
  CHECK_EQ(int(fake::startups().size()), 1);
  fake::startups()[0]();
  CHECK(at("level 17 1") == 0 && at("output 17 1") == 1 && at("hold 17") == 2);
  w154::beginStart();
  levelsBeforeOutputs();
  CHECK(fake::s().pins[17].held && fake::s().pins[17].level);
  CHECK(!fake::s().pins[6].level && fake::s().pins[6].output && !fake::s().pins[42].level && fake::s().pins[42].output);   // both rails: low = on
}

TEST(S7_03_wake_causes) {
  using platform::Wake;
  const auto after = [](int reset, uint64_t by) {
    fresh();
    fake::s().reset = reset, fake::s().wokenBy = by;
    w154::beginStart();
    return w154::power().wake();
  };
  CHECK(after(ESP_RST_POWERON, 0) == Wake::PowerOn);
  CHECK(after(ESP_RST_DEEPSLEEP, 1u << 18) == Wake::Button);
  CHECK(after(ESP_RST_DEEPSLEEP, 0) == Wake::Timer);
  CHECK(after(ESP_RST_SW, 0) == Wake::Restart);
  for (int crash : {ESP_RST_PANIC, ESP_RST_INT_WDT, ESP_RST_TASK_WDT, ESP_RST_WDT, ESP_RST_BROWNOUT, ESP_RST_CPU_LOCKUP}) {
    after(ESP_RST_POWERON, 0);
    for (FakeTimer* t : fakeTimers()) if (std::string(t->args.name) == "good start" && t->due >= 0) t->args.callback(nullptr);
    CHECK(after(crash, 0) == Wake::Crash);
  }
}

TEST(S7_03_sleep_order_and_wake_pin) {
  fresh();
  CHECK(!w154::beginStart() && w154::beginBuses() && w154::beginAudio() && w154::beginPanel());
  platform::CardInfo info;
  CHECK(w154::card().open(info) && w154::audio().openOutput(16000));
  fake::s().now = 60000, fake::s().trace.clear();
  bool slept = false;
  try { w154::power().sleep(3600); } catch (fake::Asleep) { slept = true; }
  CHECK(slept);
  CHECK_EQ(count("wake pins 40000 0"), 1);                 // GPIO18 alone, any low
  CHECK_EQ(count("wake after 3600"), 1);
  // Everything that needs a rail ends before that rail goes: 42 sound, 6 panel. Both are off when high.
  const int soundOff = at("level 42 1"), panelOff = at("level 6 1");
  CHECK(at("sound out off") >= 0 && at("sound out off") < soundOff);
  CHECK(at("i2c 18 32") >= 0 && at("i2c 18 32") < at("sound out off"));
  CHECK(at("level 46 0") >= 0 && at("level 46 0") < at("sound out off"));
  CHECK(at("level 46 0") < at("i2c 18 32"));
  CHECK(soundOff >= 0 && panelOff > 0 && at("wifi off") >= 0 && at("net off") >= 0);
  CHECK_EQ(fakeHosts, 0);                                  // the card is closed
  CHECK_EQ(at("asleep"), int(fake::s().trace.size()) - 1);
  CHECK_EQ(count("level 17 0") + count("input 17"), 0);
  levelsBeforeOutputs();
  CHECK(fakeSent.size() >= 2 && fakeSent.substr(fakeSent.size() - 2) == std::string("\x10\x01", 2));   // the panel's own sleep
}

namespace {
struct Ideas final : platform::BluetoothEvents {
  std::vector<std::string> seen;
  void connected(int p) override { seen.push_back("connected " + std::to_string(p)); }
  void disconnected(int p) override { seen.push_back("gone " + std::to_string(p)); }
  void paired(int p, bool ok) override { seen.push_back((ok ? "paired " : "refused ") + std::to_string(p)); }
  void written(int p, platform::Characteristic c, std::string_view v) override { seen.push_back("wrote " + std::to_string(p) + " " + std::to_string(int(c)) + " " + std::string(v)); }
  std::string valueOf(int, platform::Characteristic) override { return "abcdef"; }
};
int happens(ble_gap_event e) { return fakeRadio.event(&e, nullptr); }
}  // namespace

TEST(S7_03_bluetooth_protection_and_pairing) {
  using platform::Characteristic;
  static Ideas ideas;
  fresh();
  platform::Bluetooth& b = w154::bluetooth();
  CHECK(b.start("Ideas Recorder", ideas));
  CHECK_EQ(int(ble_hs_cfg.sm_sec_lvl), 1);                 // closed until Connect opens it
  b.allowPairing(true);
  CHECK_EQ(int(ble_hs_cfg.sm_sec_lvl), 0);
  b.allowPairing(false);
  CHECK_EQ(int(ble_hs_cfg.sm_sec_lvl), 1);
  CHECK(ble_hs_cfg.sm_sc && ble_hs_cfg.sm_bonding && !ble_hs_cfg.sm_mitm && !ble_hs_cfg.sm_sc_only);
  CHECK_EQ(int(ble_hs_cfg.sm_io_cap), int(BLE_HS_IO_NO_INPUT_OUTPUT));
  // Spec 5.7: the setup status is open to read. Everything else needs an encrypted link, for each way it can be used.
  const ble_gatt_chr_def* c = fakeRadio.service->characteristics;
  for (int i = 0; i < 6; i++) {
    CHECK(c[i].uuid);
    if (Characteristic(i) == Characteristic::SetupStatus) { CHECK_EQ(c[i].flags, uint32_t(BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY)); continue; }
    CHECK(!(c[i].flags & BLE_GATT_CHR_F_READ) || c[i].flags & BLE_GATT_CHR_F_READ_ENC);
    CHECK(!(c[i].flags & BLE_GATT_CHR_F_WRITE) || c[i].flags & BLE_GATT_CHR_F_WRITE_ENC);
    CHECK(!(c[i].flags & BLE_GATT_CHR_F_NOTIFY) || c[i].flags & BLE_GATT_CHR_F_NOTIFY_INDICATE_ENC);
  }
  CHECK(!c[6].uuid);
  CHECK(c[int(Characteristic::Commands)].flags & BLE_GATT_CHR_F_WRITE && c[int(Characteristic::Replies)].flags & BLE_GATT_CHR_F_NOTIFY);

  ble_hs_cfg.sync_cb();
  CHECK(fakeRadio.advertising && fakeRadio.how.itvl_min == 1636);
  const std::string address = fakeRadio.address;
  CHECK_EQ(fakeNvs["address"], address);                   // the same after a restart
  // One link: nothing before pairing, more speed only after it, and still visible for others.
  fakeRadio.advertising = false;
  happens({.type = BLE_GAP_EVENT_CONNECT, .connect = {0, 5}});
  CHECK(fakeRadio.advertising && ideas.seen.back() == "connected 5");
  const uint16_t replies = *c[int(Characteristic::Replies)].val_handle;
  happens({.type = BLE_GAP_EVENT_SUBSCRIBE, .subscribe = {5, replies, 1}});
  CHECK(!b.linked(5) && !b.notify(5, Characteristic::Replies, "x") && count("fast radio") == 0);
  happens({.type = BLE_GAP_EVENT_ENC_CHANGE, .enc_change = {0, 5}});
  CHECK(b.linked(5) && ideas.seen.back() == "paired 5" && count("fast radio") == 1 && count("longer packets") == 1);
  CHECK(b.notify(5, Characteristic::Replies, "x") && fakeRadio.notified.back() == std::pair(replies, std::string("x")));
  CHECK(!b.notify(5, Characteristic::Extension, "x"));     // not asked for
  CHECK(!b.notify(5, Characteristic::Replies, std::string(183, 'x')));     // longer than this link can carry
  fakeRadio.buffers = 5;
  CHECK(!b.notify(5, Characteristic::Replies, "x"));
  fakeRadio.buffers = 50;
  // Reading and writing.
  const int commands = int(Characteristic::Commands);
  os_mbuf m{"ls"};
  ble_gatt_access_ctxt write{BLE_GATT_ACCESS_OP_WRITE_CHR, &m, 0};
  CHECK_EQ(c[commands].access_cb(5, 0, &write, c[commands].arg), 0);
  CHECK_EQ(ideas.seen.back(), std::string("wrote 5 ") + std::to_string(commands) + " ls");
  m.data.assign(513, 'x');
  CHECK(c[commands].access_cb(5, 0, &write, c[commands].arg) != 0);
  m.data.clear();
  ble_gatt_access_ctxt read{BLE_GATT_ACCESS_OP_READ_CHR, &m, 0};
  CHECK(c[1].access_cb(5, 0, &read, c[1].arg) == 0 && m.data == "abcdef");
  happens({.type = BLE_GAP_EVENT_DISCONNECT, .disconnect = {0, {5, {}}}});
  CHECK(!b.linked(5) && ideas.seen.back() == "gone 5" && fakeRadio.address == address);
  // Forgetting everything also takes a new address.
  CHECK(b.forgetAll() && count("keys erased") == 2 && fakeRadio.address != address && fakeRadio.advertising);
  b.stop();
}

// The cable of a release image: only lines the handler answers are answered, whole, and noise is no line.
TEST(REQ_WIRE_4_usb_answers_only_what_the_handler_knows) {
  fresh();
  fake::s().usbOut.clear();
  fake::s().usbIn = "\r\n" + std::string(600, 'x') + "\nSCREEN?\n\nIDEAS CONNECT\r\nunfinished";
  std::vector<std::string> asked;
  try {
    w154::serveUsb([&](std::string_view line) { asked.emplace_back(line); return std::string(line == "IDEAS CONNECT" ? "IDEAS OK" : ""); });
  } catch (const fake::Asleep&) {}
  CHECK_EQ(asked.size(), 2u);
  CHECK_EQ(fake::s().usbOut, "IDEAS OK\n");
}
