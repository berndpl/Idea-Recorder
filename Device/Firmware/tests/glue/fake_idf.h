// A stand-in for the parts of ESP-IDF that boards/waveshare_154/idf/ calls, so that the last layer before the hardware
// is tested on the Mac as well. Each call writes one line into fake::trace and the settings it got stay readable.
// Names, order of members and default values follow ESP-IDF v6.1.1; the firmware build itself proves that the code fits
// the real headers. CMake makes an empty header of every name used there that includes this one.
#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace fake {
struct Pin { bool level = false, output = false, held = false, input = false, outside = true; int interrupts = 0; void (*edge)(void*) = nullptr; void* arg = nullptr; };
struct Asleep {};                                 // thrown instead of sleeping
struct State {
  std::vector<std::string> trace;
  std::map<int, Pin> pins;
  std::map<int, std::map<int, uint8_t>> i2c;      // address, register
  int i2cErrors = 0, busResets = 0;
  int64_t now = 0;
  int cardInitErrors = 0, cardErrors = 0, cardStatus = 0, sectorSize = 512;
  uint32_t cardSectors = 1000;
  std::vector<uint8_t> card;
  int adcErrors = 0, adcMv = 2000, reset = 1;
  uint64_t wokenBy = 0;
  bool usb = false;
  std::string usbIn, usbOut;                      // what the computer sends, and what it received
};
inline State& s() { static State state; return state; }
inline std::vector<int (*)()>& startups() { static std::vector<int (*)()> all; return all; }
template <class... A> void note(const char* format, A... a) {
  char line[120];
  std::snprintf(line, sizeof line, format, a...);
  s().trace.push_back(line);
}
inline void note(const char* line) { s().trace.push_back(line); }
bool internal(const void* p);                     // memory the DMA can reach
}  // namespace fake

using esp_err_t = int;
#define ESP_OK 0
#define ESP_FAIL (-1)
#define IRAM_ATTR
#define DMA_ATTR alignas(4)
#define RTC_NOINIT_ATTR
#define RTC_DATA_ATTR
#define BIT(n) (1u << (n))

// ---- GPIO
enum gpio_num_t : int { GPIO_NUM_NC = -1 };
enum { GPIO_MODE_INPUT, GPIO_FLOATING, GPIO_INTR_ANYEDGE = 3, ESP_INTR_FLAG_IRAM = 1 << 10 };
inline int gpio_set_level(gpio_num_t p, uint32_t v) { fake::s().pins[p].level = v; fake::note("level %d %d", int(p), int(v)); return 0; }
inline int gpio_output_enable(gpio_num_t p) { fake::s().pins[p].output = true; fake::note("output %d %d", int(p), int(fake::s().pins[p].level)); return 0; }
inline int gpio_set_direction(gpio_num_t p, int) { fake::s().pins[p].output = false; fake::note("input %d", int(p)); return 0; }
inline int gpio_set_pull_mode(gpio_num_t, int) { return 0; }
inline int gpio_get_level(gpio_num_t p) { return fake::s().pins[p].outside; }
inline int gpio_hold_en(gpio_num_t p) { fake::s().pins[p].held = true; return 0; }
inline int gpio_hold_dis(gpio_num_t p) { fake::s().pins[p].held = false; return 0; }
inline int gpio_install_isr_service(int flags) { fake::note("isr service %d", flags); return 0; }
inline int gpio_set_intr_type(gpio_num_t p, int type) { fake::s().pins[p].interrupts = type; return 0; }
inline int gpio_isr_handler_add(gpio_num_t p, void (*f)(void*), void* a) { fake::s().pins[p].edge = f, fake::s().pins[p].arg = a; return 0; }
inline int rtc_gpio_deinit(gpio_num_t p) { fake::note("rtc off %d", int(p)); return 0; }
struct gpio_dev_t {};
inline gpio_dev_t GPIO;
#define SIG_GPIO_OUT_IDX 256
#define PIN_FUNC_GPIO 1
inline int gpio_ll_get_level(gpio_dev_t*, uint32_t p) { return fake::s().pins[int(p)].outside; }
inline void gpio_ll_set_level(gpio_dev_t*, uint32_t p, uint32_t v) { gpio_set_level(gpio_num_t(p), v); }
inline void gpio_ll_set_output_signal_matrix_source(gpio_dev_t*, uint32_t, uint32_t, bool) {}
inline void gpio_ll_output_enable(gpio_dev_t*, uint32_t p) { gpio_output_enable(gpio_num_t(p)); }
inline void gpio_ll_func_sel(gpio_dev_t*, uint8_t, uint32_t) {}
inline void rtcio_ll_force_hold_enable(int p) { fake::s().pins[p].held = true; fake::note("hold %d", p); }

// ---- FreeRTOS and time
using TickType_t = uint32_t;
using BaseType_t = int;
using TaskHandle_t = void*;
using SemaphoreHandle_t = void*;
#define pdTRUE 1
#define pdFALSE 0
#define portMAX_DELAY 0xffffffffu
#define pdMS_TO_TICKS(ms) TickType_t(ms)
#define portYIELD_FROM_ISR() ((void)0)
inline void vTaskDelay(TickType_t t) { fake::s().now += t; fake::note("wait %d", int(t)); }
inline void vTaskNotifyGiveFromISR(TaskHandle_t, BaseType_t*) {}
inline uint32_t ulTaskNotifyTake(int, TickType_t) { throw fake::Asleep{}; }
inline TaskHandle_t xTaskGetCurrentTaskHandle() { return &fake::s(); }
inline SemaphoreHandle_t xSemaphoreCreateMutex() { return &fake::s(); }
inline int xSemaphoreTake(SemaphoreHandle_t, TickType_t) { return pdTRUE; }
inline int xSemaphoreGive(SemaphoreHandle_t) { return pdTRUE; }
struct esp_timer_create_args_t { void (*callback)(void*); void* arg; const char* name; };
struct FakeTimer { esp_timer_create_args_t args; int64_t due = -1; };
using esp_timer_handle_t = FakeTimer*;
inline int64_t esp_timer_get_time() { return fake::s().now * 1000; }
inline std::vector<FakeTimer*>& fakeTimers() { static std::vector<FakeTimer*> all; return all; }
inline int esp_timer_create(const esp_timer_create_args_t* a, esp_timer_handle_t* out) { *out = new FakeTimer{*a}; fakeTimers().push_back(*out); return 0; }
inline int esp_timer_start_once(esp_timer_handle_t t, uint64_t us) { t->due = fake::s().now + int64_t(us / 1000); return 0; }
inline int esp_timer_stop(esp_timer_handle_t t) { if (t) t->due = -1; return 0; }

// ---- SPI
enum { SPI2_HOST = 1, SPI_DMA_CH_AUTO = 3 };
struct spi_bus_config_t {
  int mosi_io_num, miso_io_num, sclk_io_num, quadwp_io_num, quadhd_io_num, data4_io_num, data5_io_num, data6_io_num, data7_io_num, max_transfer_sz;
};
struct spi_device_interface_config_t { uint8_t mode; int clock_speed_hz, spics_io_num, queue_size; uint32_t flags; };
struct spi_transaction_t { uint32_t flags; size_t length; const void* tx_buffer; };
using spi_device_handle_t = void*;
inline spi_bus_config_t fakeSpi;
inline spi_device_interface_config_t fakePanel;
inline std::string fakeSent;
inline int spi_bus_initialize(int, const spi_bus_config_t* c, int) { fakeSpi = *c; return 0; }
inline int spi_bus_add_device(int, const spi_device_interface_config_t* c, spi_device_handle_t* out) { fakePanel = *c; *out = &fakePanel; return 0; }
inline int spi_device_transmit(spi_device_handle_t, spi_transaction_t* t) {
  if (t->length / 8 > size_t(fakeSpi.max_transfer_sz) || !fake::internal(t->tx_buffer)) return ESP_FAIL;
  fakeSent.append(static_cast<const char*>(t->tx_buffer), t->length / 8);
  return 0;
}
inline int spi_device_polling_transmit(spi_device_handle_t d, spi_transaction_t* t) { return spi_device_transmit(d, t); }

// ---- I2C
enum { I2C_NUM_0 = 0, I2C_CLK_SRC_DEFAULT = 1, I2C_ADDR_BIT_LEN_7 = 0 };
struct i2c_master_bus_config_t { int i2c_port; gpio_num_t sda_io_num, scl_io_num; int clk_source; uint8_t glitch_ignore_cnt; };
struct i2c_device_config_t { int dev_addr_length; uint16_t device_address; uint32_t scl_speed_hz; };
using i2c_master_bus_handle_t = void*;
using i2c_master_dev_handle_t = i2c_device_config_t*;
inline i2c_master_bus_config_t fakeI2c;
inline int i2c_new_master_bus(const i2c_master_bus_config_t* c, i2c_master_bus_handle_t* out) { fakeI2c = *c; *out = &fakeI2c; return 0; }
inline int i2c_master_bus_add_device(i2c_master_bus_handle_t, const i2c_device_config_t* c, i2c_master_dev_handle_t* out) { *out = new i2c_device_config_t(*c); return 0; }
inline int i2c_master_transmit(i2c_master_dev_handle_t d, const uint8_t* data, size_t n, int limit) {
  if (limit <= 0 || limit > 100) return ESP_FAIL;
  if (fake::s().i2cErrors) return fake::s().i2cErrors--, ESP_FAIL;
  for (size_t i = 1; i < n; i++) fake::s().i2c[d->device_address][data[0] + int(i) - 1] = data[i];
  fake::note("i2c %02x %02x", int(d->device_address), int(data[0]));
  return 0;
}
inline int i2c_master_transmit_receive(i2c_master_dev_handle_t d, const uint8_t* reg, size_t, uint8_t* out, size_t n, int limit) {
  if (limit <= 0 || limit > 100) return ESP_FAIL;
  if (fake::s().i2cErrors) return fake::s().i2cErrors--, ESP_FAIL;
  for (size_t i = 0; i < n; i++) out[i] = fake::s().i2c[d->device_address][*reg + int(i)];
  return 0;
}
inline int i2c_master_bus_reset(i2c_master_bus_handle_t) { fake::s().busResets++; return 0; }

// ---- I2S
enum { I2S_NUM_0, I2S_ROLE_MASTER = 0, I2S_CLK_SRC_DEFAULT = 0, I2S_DATA_BIT_WIDTH_16BIT = 16, I2S_SLOT_BIT_WIDTH_AUTO = 0, I2S_SLOT_MODE_MONO = 1 };
enum { I2S_MCLK_MULTIPLE_128 = 128, I2S_MCLK_MULTIPLE_256 = 256, I2S_MCLK_MULTIPLE_384 = 384 };
enum { I2S_STD_SLOT_LEFT = 1, I2S_STD_SLOT_RIGHT = 2, I2S_STD_SLOT_BOTH = 3 };
struct i2s_chan_config_t { int id, role; uint32_t dma_desc_num, dma_frame_num; bool auto_clear; };
struct i2s_std_clk_config_t { uint32_t sample_rate_hz; int clk_src, mclk_multiple; uint32_t bclk_div; };
struct i2s_std_slot_config_t { int data_bit_width, slot_bit_width, slot_mode, slot_mask; uint32_t ws_width; bool ws_pol, bit_shift; };
struct FakeInvert { uint32_t mclk_inv, bclk_inv, ws_inv; };
struct i2s_std_gpio_config_t { gpio_num_t mclk, bclk, ws, dout, din; FakeInvert invert_flags; };
struct i2s_std_config_t { i2s_std_clk_config_t clk_cfg; i2s_std_slot_config_t slot_cfg; i2s_std_gpio_config_t gpio_cfg; };
#define I2S_CHANNEL_DEFAULT_CONFIG(id, role) {id, role, 6, 240, false}
#define I2S_STD_CLK_DEFAULT_CONFIG(rate) {rate, I2S_CLK_SRC_DEFAULT, I2S_MCLK_MULTIPLE_256, 8}
#define I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(bits, mode) {bits, I2S_SLOT_BIT_WIDTH_AUTO, mode, I2S_STD_SLOT_LEFT, bits, false, true}
struct FakeChannel { bool out, on = false; i2s_chan_config_t c; i2s_std_config_t std = {}; };
using i2s_chan_handle_t = FakeChannel*;
struct i2s_event_data_t { size_t size; };
struct i2s_event_callbacks_t { bool (*on_recv)(i2s_chan_handle_t, i2s_event_data_t*, void*); bool (*on_recv_q_ovf)(i2s_chan_handle_t, i2s_event_data_t*, void*); };
inline i2s_chan_handle_t fakeOut, fakeIn;
inline i2s_event_callbacks_t fakeSoundEvents;
inline int i2s_new_channel(const i2s_chan_config_t* c, i2s_chan_handle_t* out, i2s_chan_handle_t* in) {
  if (out) *out = fakeOut = new FakeChannel{true, false, *c};
  if (in) *in = fakeIn = new FakeChannel{false, false, *c};
  return 0;
}
inline int i2s_channel_init_std_mode(i2s_chan_handle_t h, const i2s_std_config_t* c) { h->std = *c; return 0; }
inline int i2s_channel_reconfig_std_clock(i2s_chan_handle_t h, const i2s_std_clk_config_t* c) { if (h->on) return ESP_FAIL; h->std.clk_cfg = *c; return 0; }
inline int i2s_channel_register_event_callback(i2s_chan_handle_t, const i2s_event_callbacks_t* e, void*) { fakeSoundEvents = *e; return 0; }
inline int i2s_channel_enable(i2s_chan_handle_t h) { if (h->on) return ESP_FAIL; h->on = true; fake::note(h->out ? "sound out on" : "sound in on"); return 0; }
inline int i2s_channel_disable(i2s_chan_handle_t h) { if (!h->on) return ESP_FAIL; h->on = false; fake::note(h->out ? "sound out off" : "sound in off"); return 0; }
inline int i2s_channel_write(i2s_chan_handle_t h, const void*, size_t n, size_t* done, uint32_t) { *done = h->on ? n : 0; return h->on ? 0 : ESP_FAIL; }
inline int i2s_channel_read(i2s_chan_handle_t h, void*, size_t n, size_t* done, uint32_t) { *done = h->on ? n : 0; return h->on ? 0 : ESP_FAIL; }

// ---- Card
enum { SDMMC_HOST_FLAG_1BIT = 1, SDMMC_HOST_FLAG_4BIT = 2, SDMMC_HOST_FLAG_8BIT = 4, SDMMC_HOST_FLAG_DDR = 16, SDMMC_HOST_FLAG_DEINIT_ARG = 32, SDMMC_FREQ_DEFAULT = 20000 };
#define SD_OCR_SDHC_CAP (1u << 30)
struct sdmmc_host_t { uint32_t flags; int slot, max_freq_khz; };
struct sdmmc_slot_config_t { gpio_num_t clk, cmd, d0, d1, d2, d3; uint8_t width; };
struct sdmmc_csd_t { int capacity, sector_size; };
struct sdmmc_card_t { sdmmc_csd_t csd; uint32_t ocr; };
#define SDMMC_HOST_DEFAULT() {SDMMC_HOST_FLAG_8BIT | SDMMC_HOST_FLAG_4BIT | SDMMC_HOST_FLAG_1BIT | SDMMC_HOST_FLAG_DDR | SDMMC_HOST_FLAG_DEINIT_ARG, 0, SDMMC_FREQ_DEFAULT}
#define SDMMC_SLOT_CONFIG_DEFAULT() {gpio_num_t(14), gpio_num_t(15), gpio_num_t(2), gpio_num_t(4), gpio_num_t(12), gpio_num_t(13), 0}
inline sdmmc_host_t fakeHost;
inline sdmmc_slot_config_t fakeSlot;
inline int fakeHosts = 0;
inline int sdmmc_host_init() { fakeHosts++; return 0; }
inline int sdmmc_host_deinit() { fakeHosts--; return 0; }
inline int sdmmc_host_init_slot(int, const sdmmc_slot_config_t* c) { fakeSlot = *c; return 0; }
inline int sdmmc_card_init(const sdmmc_host_t* h, sdmmc_card_t* c) {
  fakeHost = *h, fake::note("card start");
  if (fake::s().cardInitErrors) return fake::s().cardInitErrors--, ESP_FAIL;
  *c = {{int(fake::s().cardSectors), fake::s().sectorSize}, SD_OCR_SDHC_CAP};
  fake::s().card.resize(fake::s().cardSectors * 512);
  return 0;
}
inline int sdmmc_read_sectors(sdmmc_card_t*, void* to, size_t at, size_t n) {
  fake::note("card read %d %d", int(at), int(n));
  if (!fake::internal(to)) return ESP_FAIL;
  if (fake::s().cardErrors) { std::memset(to, 0xEE, n * 512); return fake::s().cardErrors--, ESP_FAIL; }   // half a transfer leaves garbage
  std::memcpy(to, &fake::s().card[at * 512], n * 512);
  return 0;
}
inline int sdmmc_write_sectors(sdmmc_card_t*, const void* from, size_t at, size_t n) {
  fake::note("card write %d %d", int(at), int(n));
  if (!fake::internal(from)) return ESP_FAIL;
  if (fake::s().cardErrors) return fake::s().cardErrors--, ESP_FAIL;
  std::memcpy(&fake::s().card[at * 512], from, n * 512);
  return 0;
}
inline int sdmmc_get_status(sdmmc_card_t*) { return fake::s().cardStatus; }
inline bool esp_ptr_dma_capable(const void* p) { return fake::internal(p); }

// ---- Battery, sleep, system
enum { ADC_UNIT_1, ADC_ATTEN_DB_12 = 3, ADC_BITWIDTH_12 = 12, ADC_CHANNEL_3 = 3, ADC_CHANNEL_4 = 4 };   // on this chip channel n of unit 1 is GPIO n+1
struct adc_oneshot_unit_init_cfg_t { int unit_id; };
struct adc_oneshot_chan_cfg_t { int atten, bitwidth; };
struct adc_cali_curve_fitting_config_t { int unit_id, chan, atten, bitwidth; };
using adc_oneshot_unit_handle_t = int*;
using adc_cali_handle_t = int*;
inline adc_cali_curve_fitting_config_t fakeScale;
inline std::map<int, adc_oneshot_chan_cfg_t> fakeChannels;
inline int fakeAdcPin = -1;
inline int adc_oneshot_new_unit(const adc_oneshot_unit_init_cfg_t*, adc_oneshot_unit_handle_t* out) { static int unit; *out = &unit; return 0; }
inline int adc_oneshot_config_channel(adc_oneshot_unit_handle_t, int channel, const adc_oneshot_chan_cfg_t* c) { fakeChannels[channel] = *c; return 0; }
inline int adc_cali_create_scheme_curve_fitting(const adc_cali_curve_fitting_config_t* c, adc_cali_handle_t* out) { static int scale; fakeScale = *c, *out = &scale; return 0; }
inline int adc_oneshot_get_calibrated_result(adc_oneshot_unit_handle_t, adc_cali_handle_t, int channel, int* mv) {
  fakeAdcPin = channel + 1;
  if (fake::s().adcErrors) return fake::s().adcErrors--, ESP_FAIL;
  *mv = fake::s().adcMv;
  return fakeChannels.count(channel) ? 0 : ESP_FAIL;
}
inline bool usb_serial_jtag_is_connected() { return fake::s().usb; }
struct usb_serial_jtag_driver_config_t { uint32_t tx_buffer_size, rx_buffer_size; };
inline int usb_serial_jtag_driver_install(usb_serial_jtag_driver_config_t* c) { fake::note("usb %d %d", int(c->tx_buffer_size), int(c->rx_buffer_size)); return 0; }
inline void usb_serial_jtag_vfs_use_driver() {}
inline int usb_serial_jtag_write_bytes(const void* p, size_t n, uint32_t) { fake::s().usbOut.append(static_cast<const char*>(p), n); return int(n); }
inline int usb_serial_jtag_read_bytes(void* p, uint32_t, uint32_t) {
  std::string& in = fake::s().usbIn;
  if (in.empty()) throw fake::Asleep{};           // the computer has nothing more to say
  *static_cast<char*>(p) = in[0], in.erase(0, 1);
  return 1;
}
enum { ESP_RST_UNKNOWN, ESP_RST_POWERON, ESP_RST_EXT, ESP_RST_SW, ESP_RST_PANIC, ESP_RST_INT_WDT, ESP_RST_TASK_WDT, ESP_RST_WDT, ESP_RST_DEEPSLEEP,
       ESP_RST_BROWNOUT, ESP_RST_SDIO, ESP_RST_USB, ESP_RST_JTAG, ESP_RST_EFUSE, ESP_RST_PWR_GLITCH, ESP_RST_CPU_LOCKUP };
inline int esp_reset_reason() { return fake::s().reset; }
enum { ESP_EXT1_WAKEUP_ANY_LOW, ESP_EXT1_WAKEUP_ANY_HIGH };
inline int esp_sleep_enable_ext1_wakeup_io(uint64_t mask, int how) { fake::note("wake pins %llx %d", static_cast<unsigned long long>(mask), how); return 0; }
inline int esp_sleep_enable_timer_wakeup(uint64_t us) { fake::note("wake after %d", int(us / 1000000)); return 0; }
inline uint64_t esp_sleep_get_ext1_wakeup_status() { return fake::s().wokenBy; }
[[noreturn]] inline void esp_deep_sleep_start() { fake::note("asleep"); throw fake::Asleep{}; }
[[noreturn]] inline void esp_restart() { fake::note("restart"); throw fake::Asleep{}; }
#define ESP_SYSTEM_INIT_FN(f, ...) static int f(); static const int f##_known = (fake::startups().push_back(f), 0); static int f()
inline int esp_flash_get_size(void*, uint32_t* out) { *out = 8u << 20; return 0; }
inline bool esp_psram_is_initialized() { return true; }
inline size_t esp_psram_get_size() { return 8u << 20; }

// ---- Settings memory
enum { NVS_READWRITE = 1, NVS_READWRITE_PURGE = 2 };
using nvs_handle_t = int;
inline std::map<std::string, std::string> fakeNvs;
inline int nvs_open(const char*, int, nvs_handle_t* h) { *h = 1; return 0; }
inline void nvs_close(nvs_handle_t) {}
inline int nvs_commit(nvs_handle_t) { return 0; }
inline int nvs_erase_all(nvs_handle_t) { fakeNvs.clear(); fake::note("keys erased"); return 0; }
inline int nvs_purge_all(nvs_handle_t) { return 0; }
inline int nvs_get_blob(nvs_handle_t, const char* k, void* to, size_t* n) {
  if (!fakeNvs.count(k)) return ESP_FAIL;
  *n = fakeNvs[k].copy(static_cast<char*>(to), *n);
  return 0;
}
inline int nvs_set_blob(nvs_handle_t, const char* k, const void* from, size_t n) { fakeNvs[k].assign(static_cast<const char*>(from), n); return 0; }

// ---- Bluetooth (NimBLE)
#define CONFIG_BT_NIMBLE_MAX_CONNECTIONS 3
#define BLE_HS_CONN_HANDLE_NONE 0xffff
#define BLE_HS_FOREVER INT32_MAX
enum { BLE_UUID_TYPE_128 = 128, BLE_ERR_REM_USER_CONN_TERM = 0x13, BLE_HS_IO_NO_INPUT_OUTPUT = 3, BLE_SM_PAIR_KEY_DIST_ENC = 1, BLE_SM_PAIR_KEY_DIST_ID = 2 };
enum { BLE_GATT_CHR_F_READ = 0x2, BLE_GATT_CHR_F_WRITE = 0x8, BLE_GATT_CHR_F_NOTIFY = 0x10, BLE_GATT_CHR_F_READ_ENC = 0x200, BLE_GATT_CHR_F_WRITE_ENC = 0x1000, BLE_GATT_CHR_F_NOTIFY_INDICATE_ENC = 0x10000 };
enum { BLE_GATT_SVC_TYPE_PRIMARY = 1, BLE_GATT_ACCESS_OP_READ_CHR = 0, BLE_GATT_ACCESS_OP_WRITE_CHR = 1 };
enum { BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN = 13, BLE_ATT_ERR_UNLIKELY = 14, BLE_ATT_ERR_INSUFFICIENT_RES = 17 };
enum { BLE_GAP_EVENT_CONNECT, BLE_GAP_EVENT_DISCONNECT, BLE_GAP_EVENT_ADV_COMPLETE = 9, BLE_GAP_EVENT_ENC_CHANGE, BLE_GAP_EVENT_SUBSCRIBE = 14, BLE_GAP_EVENT_REPEAT_PAIRING = 17 };
enum { BLE_GAP_REPEAT_PAIRING_RETRY = 1, BLE_GAP_LE_PHY_2M_MASK = 2, BLE_HS_ADV_F_DISC_GEN = 2, BLE_HS_ADV_F_BREDR_UNSUP = 4, BLE_GAP_CONN_MODE_UND = 2, BLE_GAP_DISC_MODE_GEN = 2, BLE_OWN_ADDR_RANDOM = 1 };
struct ble_uuid_t { uint8_t type; };
struct ble_uuid128_t { ble_uuid_t u; uint8_t value[16]; };
struct os_mbuf { std::string data; };
struct ble_addr_t { uint8_t type; uint8_t val[6]; };
struct FakeStackSettings {
  void (*sync_cb)(); int (*store_status_cb)(void*, void*);
  uint8_t sm_io_cap; unsigned sm_bonding : 1, sm_mitm : 1, sm_sc : 1, sm_sc_only : 1; uint8_t sm_our_key_dist, sm_their_key_dist, sm_sec_lvl;
};
inline FakeStackSettings ble_hs_cfg;
struct ble_gatt_access_ctxt { uint8_t op; os_mbuf* om; uint16_t offset; };
struct ble_gatt_chr_def { const ble_uuid_t* uuid; int (*access_cb)(uint16_t, uint16_t, ble_gatt_access_ctxt*, void*); void* arg; void* descriptors; uint32_t flags; uint8_t min_key_size; uint16_t* val_handle; };
struct ble_gatt_svc_def { uint8_t type; const ble_uuid_t* uuid; const ble_gatt_svc_def** includes; const ble_gatt_chr_def* characteristics; };
struct ble_gap_conn_desc { uint16_t conn_handle; ble_addr_t peer_id_addr; };
struct ble_gap_event {
  uint8_t type;
  struct { int status; uint16_t conn_handle; } connect, enc_change;
  struct { int reason; ble_gap_conn_desc conn; } disconnect;
  struct { uint16_t conn_handle; } repeat_pairing;
  struct { uint16_t conn_handle, attr_handle; uint8_t cur_notify; } subscribe;
};
struct ble_gap_upd_params { uint16_t itvl_min, itvl_max, latency, supervision_timeout; };
struct ble_gap_adv_params { uint8_t conn_mode, disc_mode; uint16_t itvl_min, itvl_max; };
struct ble_hs_adv_fields { uint8_t flags; const ble_uuid128_t* uuids128; uint8_t num_uuids128; unsigned uuids128_is_complete : 1; const uint8_t* name; uint8_t name_len; unsigned name_is_complete : 1; };
struct FakeRadio {
  const ble_gatt_svc_def* service = nullptr;
  int (*event)(ble_gap_event*, void*) = nullptr;
  bool advertising = false;
  std::string name, address;
  ble_gap_adv_params how = {};
  std::vector<std::pair<uint16_t, std::string>> notified;
  int buffers = 50;
};
inline FakeRadio fakeRadio;
inline int nimble_port_init() { return 0; }
inline int nimble_port_stop() { return 0; }
inline int nimble_port_deinit() { return 0; }
inline void nimble_port_run() {}
inline void nimble_port_freertos_init(void (*)(void*)) {}
inline void nimble_port_freertos_deinit() {}
inline int ble_store_util_status_rr(void*, void*) { return 0; }
inline int ble_store_util_delete_peer(const ble_addr_t*) { fake::note("pairing forgotten"); return 0; }
inline int ble_store_clear() { fake::note("pairings cleared"); return 0; }
inline void ble_svc_gap_init() {}
inline void ble_svc_gatt_init() {}
inline int ble_svc_gap_device_name_set(const char* n) { fakeRadio.name = n; return 0; }
inline int ble_att_set_preferred_mtu(uint16_t) { return 0; }
inline uint16_t ble_att_mtu(uint16_t) { return 185; }
inline int ble_gatts_count_cfg(const ble_gatt_svc_def*) { return 0; }
inline int ble_gatts_add_svcs(const ble_gatt_svc_def* s) {
  fakeRadio.service = s;
  uint16_t n = 10;
  for (const ble_gatt_chr_def* c = s->characteristics; c->uuid; c++) *c->val_handle = n++;
  return 0;
}
inline int os_msys_num_free() { return fakeRadio.buffers; }
inline os_mbuf* ble_hs_mbuf_from_flat(const void* d, uint16_t n) { return new os_mbuf{std::string(static_cast<const char*>(d), n)}; }
inline int ble_hs_mbuf_to_flat(const os_mbuf* m, void* to, uint16_t room, uint16_t* n) {
  if (m->data.size() > room) return 1;
  *n = uint16_t(m->data.copy(static_cast<char*>(to), room));
  return 0;
}
inline int os_mbuf_append(os_mbuf* m, const void* d, uint16_t n) { m->data.append(static_cast<const char*>(d), n); return 0; }
inline int ble_gatts_notify_custom(uint16_t, uint16_t handle, os_mbuf* m) { fakeRadio.notified.push_back({handle, m->data}); delete m; return 0; }
inline int ble_gap_terminate(uint16_t, uint8_t) { fake::note("link ended"); return 0; }
inline int ble_gap_conn_find(uint16_t, ble_gap_conn_desc*) { return 0; }
inline int ble_gap_set_data_len(uint16_t, uint16_t, uint16_t) { fake::note("longer packets"); return 0; }
inline int ble_gap_set_prefered_le_phy(uint16_t, uint8_t, uint8_t, uint16_t) { fake::note("fast radio"); return 0; }
inline int ble_gap_update_params(uint16_t, const ble_gap_upd_params*) { return 0; }
inline int ble_hs_id_gen_rnd(int, ble_addr_t* a) { static uint8_t n = 0; std::memset(a->val, ++n, 6); return 0; }
inline int ble_hs_id_set_rnd(const uint8_t* a) { fakeRadio.address.assign(reinterpret_cast<const char*>(a), 6); return 0; }
inline int ble_gap_adv_stop() { fakeRadio.advertising = false; return 0; }
inline int ble_gap_adv_active() { return fakeRadio.advertising; }
inline int ble_gap_adv_set_fields(const ble_hs_adv_fields*) { return 0; }
inline int ble_gap_adv_rsp_set_fields(const ble_hs_adv_fields*) { return 0; }
inline int ble_gap_adv_start(uint8_t, const ble_addr_t*, int32_t, const ble_gap_adv_params* p, int (*f)(ble_gap_event*, void*), void*) {
  fakeRadio.event = f, fakeRadio.how = *p, fakeRadio.advertising = true;
  return 0;
}
