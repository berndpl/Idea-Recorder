#include <algorithm>
#include <atomic>
#include <array>
#include <cstring>

#include "boards/waveshare_154/idf/parts.h"
#include "boards/waveshare_154/logic/identity.h"
#include "boards/waveshare_154/logic/pairing.h"
#include "host/ble_hs.h"
#include "host/ble_store.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "nvs.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

extern "C" void ble_store_config_init(void);      // ESP-IDF declares it in no header (see its bleprph example)

namespace w154 {
namespace {
using platform::Characteristic;

constexpr int kPeers = CONFIG_BT_NIMBLE_MAX_CONNECTIONS, kCharacteristics = 6, kLongest = 512;
constexpr uint16_t kNone = BLE_HS_CONN_HANDLE_NONE;
constexpr uint16_t kAdvertising = 1636;           // 1022.5 ms in units of 0.625 ms: "about once a second" (X-BLE-1)
constexpr int kSpareBuffers = 6;                  // left free by notifications, so that answers always have room

uint16_t g_handles[kCharacteristics];

ble_uuid128_t uuid(const std::array<uint8_t, 16>& number) {
  ble_uuid128_t u = {};
  u.u.type = BLE_UUID_TYPE_128;
  std::reverse_copy(number.begin(), number.end(), u.value);
  return u;
}

class Peripheral final : public platform::Bluetooth {
 public:
  bool start(const std::string& name, platform::BluetoothEvents& events) override {
    if (running_) return true;
    events_ = &events;
    name_ = announcedName(identity(), name);
    bool ok = false;
    onInternalStack([&] { ok = begin(); });
    if (!ok) log("[Bluetooth] does not start");
    return running_ = ok;
  }
  void stop() override {
    if (!running_) return;
    running_ = false;
    onInternalStack([] {
      if (nimble_port_stop() == 0) nimble_port_deinit();
    });
    platform::Lock l(*lock_);
    for (Peer& p : peers_) p = {};
  }
  void allowPairing(bool allowed) override {
    platform::Lock l(*lock_);
    rules_.allow(allowed);
    // Level 1 makes the stack answer every pairing request with "not supported", before a key or a bond exists
    // (ESP-IDF 6.1.1, NimBLE ble_sm.c, ble_sm_pair_req_rx). Phones that are already paired only send their key and
    // are not affected. The other uses of this value concern notifications we receive, and we receive none.
    ble_hs_cfg.sm_sec_lvl = allowed ? 0 : 1;
  }
  bool notify(int peer, Characteristic c, std::string_view value) override {
    {
      platform::Lock l(*lock_);
      const Peer* p = find(peer);
      if (!p || !(p->listens >> int(c) & 1) || (c != Characteristic::SetupStatus && !p->paired)) return false;
    }
    if (value.size() > size_t(payload(peer)) || os_msys_num_free() < kSpareBuffers) return false;
    os_mbuf* om = ble_hs_mbuf_from_flat(value.data(), uint16_t(value.size()));
    return om && ble_gatts_notify_custom(uint16_t(peer), g_handles[int(c)], om) == 0;   // frees om in any case
  }
  bool linked(int peer) override {
    platform::Lock l(*lock_);
    const Peer* p = find(peer);
    return p && p->paired;
  }
  void calm(bool on) override {
    calm_ = on;
    if (running_) for (int id : ids()) if (linked(id)) rhythm(uint16_t(id));
  }
  int payload(int peer) override {
    const int mtu = ble_att_mtu(uint16_t(peer));
    return mtu ? std::min(kLongest, mtu - 3) : 20;
  }
  bool forgetAll() override {
    bool ok = false;
    onInternalStack([&] {
      if (running_) {
        for (int id : ids()) ble_gap_terminate(uint16_t(id), BLE_ERR_REM_USER_CONN_TERM);
        ok = ble_store_clear() == 0;
      } else {
        ok = true;
      }
      // The keys' bytes as well, not only their entries. A new address, because phones still hold the old pairing.
      for (const char* space : {"nimble_bond", kSpace}) {
        nvs_handle_t h;
        if (nvs_open(space, NVS_READWRITE_PURGE, &h) != ESP_OK) continue;
        ok = nvs_erase_all(h) == ESP_OK && nvs_purge_all(h) == ESP_OK && nvs_commit(h) == ESP_OK && ok;
        nvs_close(h);
      }
      platform::Lock l(*lock_);
      renew_ = true;
    });
    if (running_) onInternalStack([&] { advertise(); });
    return ok;
  }

 private:
  struct Peer {
    uint16_t handle = kNone;
    bool paired = false;
    uint8_t listens = 0;                          // one bit per characteristic
    std::string reading;                          // the value of a read that takes several packets
  };
  static constexpr char kSpace[] = "ble";

  static Peripheral& self() { return static_cast<Peripheral&>(bluetooth()); }

  bool begin() {
    if (nimble_port_init() != ESP_OK) return false;
    ble_hs_cfg.sync_cb = [] { self().synced(); };
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;     // full: the oldest pairing makes room
    // LE Secure Connections only, bonding, no code (spec 5.7).
    ble_hs_cfg.sm_io_cap = BLE_HS_IO_NO_INPUT_OUTPUT;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 0;
    ble_hs_cfg.sm_sc = 1;
    // Not sm_sc_only: that mode also demands a link confirmed by a code (NimBLE ble_att_svr.c, ble_att_svr_check_perms)
    // and would refuse every protected characteristic after a pairing without one. Older pairing is refused anyway,
    // because it is not built in (CONFIG_BT_NIMBLE_SM_LEGACY=n; ble_sm.c, ble_sm_verify_auth_requirements).
    ble_hs_cfg.sm_sc_only = 0;
    ble_hs_cfg.sm_our_key_dist = ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    allowPairing(rules_.allowed());
    ble_svc_gap_init();
    ble_svc_gatt_init();
    if (ble_gatts_count_cfg(services()) || ble_gatts_add_svcs(services())) return false;
    ble_svc_gap_device_name_set(name_.c_str());
    ble_att_set_preferred_mtu(517);               // what we answer when the phone asks
    ble_store_config_init();
    nimble_port_freertos_init([](void*) {
      nimble_port_run();
      nimble_port_freertos_deinit();
    });
    return true;
  }

  static const ble_gatt_svc_def* services() {
    constexpr uint32_t read = BLE_GATT_CHR_F_READ, notify = BLE_GATT_CHR_F_NOTIFY, write = BLE_GATT_CHR_F_WRITE;
    constexpr uint32_t secureRead = read | BLE_GATT_CHR_F_READ_ENC, secureWrite = write | BLE_GATT_CHR_F_WRITE_ENC,
                       secureNotify = notify | BLE_GATT_CHR_F_NOTIFY_INDICATE_ENC;
    // In the order of platform::Characteristic; access as in the table of spec 5.7 and X-EXT-1.
    static constexpr uint32_t flags[kCharacteristics] = {
        secureWrite, read | notify, secureRead | secureNotify, secureWrite, secureNotify,
        secureRead | secureWrite | secureNotify};
    static ble_uuid128_t service = uuid(identity().service), numbers[kCharacteristics];
    static ble_gatt_chr_def characteristics[kCharacteristics + 1] = {};
    static ble_gatt_svc_def list[2] = {};
    for (int i = 0; i < kCharacteristics; i++) {
      numbers[i] = uuid(characteristicNumber(identity(), Characteristic(i)));
      characteristics[i].uuid = &numbers[i].u;
      characteristics[i].access_cb = access;
      characteristics[i].arg = reinterpret_cast<void*>(intptr_t(i));
      characteristics[i].flags = flags[i];
      characteristics[i].val_handle = &g_handles[i];
    }
    list[0].type = BLE_GATT_SVC_TYPE_PRIMARY;
    list[0].uuid = &service.u;
    list[0].characteristics = characteristics;
    return list;
  }

  // The stack has already refused unencrypted access to everything but the setup status, in the way that makes a
  // phone start pairing. Long writes arrive here in one piece.
  static int access(uint16_t handle, uint16_t, ble_gatt_access_ctxt* c, void* arg) {
    Peripheral& me = self();
    const auto what = Characteristic(intptr_t(arg));
    if (c->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
      char value[kLongest];
      uint16_t size = 0;
      if (ble_hs_mbuf_to_flat(c->om, value, sizeof value, &size)) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
      me.events_->written(handle, what, {value, size});
      return 0;
    }
    if (c->op != BLE_GATT_ACCESS_OP_READ_CHR) return BLE_ATT_ERR_UNLIKELY;
    std::string value;
    if (c->offset == 0) value = me.events_->valueOf(handle, what).substr(0, kLongest);
    platform::Lock l(*me.lock_);
    Peer* p = me.find(handle);
    if (!p) return BLE_ATT_ERR_UNLIKELY;
    if (c->offset == 0) p->reading = std::move(value);         // later parts belong to the same value
    return os_mbuf_append(c->om, p->reading.data(), uint16_t(p->reading.size())) ? BLE_ATT_ERR_INSUFFICIENT_RES : 0;
  }

  static int event(ble_gap_event* e, void*) {
    self().handle(*e);
    return e->type == BLE_GAP_EVENT_REPEAT_PAIRING ? BLE_GAP_REPEAT_PAIRING_RETRY : 0;
  }
  void handle(const ble_gap_event& e) {
    switch (e.type) {
      case BLE_GAP_EVENT_CONNECT:
        if (e.connect.status == 0) {
          {
            platform::Lock l(*lock_);
            if (Peer* free = find(kNone)) *free = Peer(), free->handle = e.connect.conn_handle;
          }
          events_->connected(e.connect.conn_handle);
        }
        advertise();
        break;
      case BLE_GAP_EVENT_DISCONNECT: {
        const uint16_t id = e.disconnect.conn.conn_handle;
        {
          platform::Lock l(*lock_);
          if (Peer* p = find(id)) *p = {};
        }
        events_->disconnected(id);
        advertise();
        break;
      }
      case BLE_GAP_EVENT_ENC_CHANGE: encrypted(e.enc_change.conn_handle, e.enc_change.status == 0); break;
      case BLE_GAP_EVENT_REPEAT_PAIRING: {        // the phone forgot us. Reached only while pairing is allowed
        ble_gap_conn_desc d;
        if (ble_gap_conn_find(e.repeat_pairing.conn_handle, &d) == 0) ble_store_util_delete_peer(&d.peer_id_addr);
        break;
      }
      case BLE_GAP_EVENT_SUBSCRIBE: {
        platform::Lock l(*lock_);
        Peer* p = find(e.subscribe.conn_handle);
        for (int i = 0; p && i < kCharacteristics; i++) {
          if (g_handles[i] != e.subscribe.attr_handle) continue;
          p->listens = uint8_t(e.subscribe.cur_notify ? p->listens | 1 << i : p->listens & ~(1 << i));
        }
        break;
      }
      case BLE_GAP_EVENT_ADV_COMPLETE: advertise(); break;
      default: break;
    }
  }
  // Fast for sending sound to a phone. Slow while the radio plays: with a connection every 15 to 30 ms, Wi-Fi got too
  // little of the shared antenna and the sound ran out (seen on a real board, 2026-12-26). Both keep Apple's rules:
  // steps of 15 ms, at least 15 ms between the two, and a limit of 2 to 6 s.
  void rhythm(uint16_t id) {
    ble_gap_upd_params p = {};
    p.itvl_min = calm_ ? 156 : 12, p.itvl_max = calm_ ? 168 : 24;   // 195 to 210 ms, 15 to 30 ms
    p.supervision_timeout = 400;                  // 4 s
    ble_gap_update_params(id, &p);
  }
  void encrypted(uint16_t id, bool ok) {
    {
      platform::Lock l(*lock_);
      ok ? rules_.succeeded() : rules_.failed();
      if (Peer* p = find(id)) p->paired = ok;
    }
    if (ok) {
      // Only now: asked for on connecting, these disturbed pairing with macOS (spec 5.7). The MTU is left to the phone:
      // Apple's systems ask for theirs themselves, and asking would need the whole client half of the stack.
      ble_gap_set_data_len(id, 251, 2120);        // the longest packet and its time in us (Bluetooth 5, LE data length)
      ble_gap_set_prefered_le_phy(id, BLE_GAP_LE_PHY_2M_MASK, BLE_GAP_LE_PHY_2M_MASK, 0);
      rhythm(id);
    }
    events_->paired(id, ok);
  }

  void synced() {
    setAddress(false);
    advertise();
  }
  // A random address that stays the same over restarts, until the pairing rules or a reset want a new one.
  void setAddress(bool fresh) {
    ble_addr_t a = {};
    size_t size = sizeof a.val;
    nvs_handle_t h;
    const bool open = nvs_open(kSpace, NVS_READWRITE, &h) == ESP_OK;
    if (fresh || !open || nvs_get_blob(h, "address", a.val, &size) != ESP_OK || size != sizeof a.val) {
      if (ble_hs_id_gen_rnd(0, &a) == 0 && open) nvs_set_blob(h, "address", a.val, sizeof a.val), nvs_commit(h);
    }
    if (open) nvs_close(h);
    if (ble_hs_id_set_rnd(a.val)) log("[Bluetooth] address refused");
  }
  // Also while a phone is connected: the app takes 12 s without a sign as "gone" (X-BLE-1).
  void advertise() {
    bool fresh;
    {
      platform::Lock l(*lock_);
      fresh = (renew_ || rules_.newAddressDue(clock().ms())) && std::all_of(peers_.begin(), peers_.end(), [](const Peer& p) { return p.handle == kNone; });
      if (fresh) rules_.addressChanged(clock().ms()), renew_ = false;
      else if (!find(kNone)) return;              // no place for another phone
    }
    if (fresh) {
      ble_gap_adv_stop();
      setAddress(true);
    }
    if (ble_gap_adv_active()) return;
    static ble_uuid128_t service = uuid(identity().service);
    ble_hs_adv_fields first = {}, more = {};      // service and name do not fit into one packet of 31 bytes
    first.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    first.uuids128 = &service;
    first.num_uuids128 = 1;
    first.uuids128_is_complete = 1;
    more.name = reinterpret_cast<const uint8_t*>(name_.data());
    more.name_len = uint8_t(std::min<size_t>(name_.size(), 29));
    more.name_is_complete = name_.size() <= 29;
    ble_gap_adv_params p = {};
    p.conn_mode = BLE_GAP_CONN_MODE_UND;
    p.disc_mode = BLE_GAP_DISC_MODE_GEN;
    p.itvl_min = kAdvertising;
    p.itvl_max = kAdvertising + 64;
    if (ble_gap_adv_set_fields(&first) || ble_gap_adv_rsp_set_fields(&more) ||
        ble_gap_adv_start(BLE_OWN_ADDR_RANDOM, nullptr, BLE_HS_FOREVER, &p, event, nullptr))
      log("[Bluetooth] cannot advertise");
  }

  Peer* find(int handle) {
    for (Peer& p : peers_) if (p.handle == handle) return &p;
    return nullptr;
  }
  std::vector<int> ids() {
    platform::Lock l(*lock_);
    std::vector<int> all;
    for (const Peer& p : peers_) if (p.handle != kNone) all.push_back(p.handle);
    return all;
  }

  std::unique_ptr<platform::Mutex> lock_ = tasks().mutex();
  platform::BluetoothEvents* events_ = nullptr;
  std::string name_;
  bool running_ = false, renew_ = false;
  std::atomic<bool> calm_{false};
  PairingRules rules_;
  std::array<Peer, kPeers> peers_;
};
}  // namespace

platform::Bluetooth& bluetooth() {
  static Peripheral p;
  return p;
}

}  // namespace w154
