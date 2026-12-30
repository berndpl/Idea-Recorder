// The application's side of services/device_state.h, for tests.
#pragma once
#include <mutex>
#include <set>

#include "platform/platform.h"
#include "services/device_state.h"

namespace support {

class FakeHost : public services::SyncHost {
 public:
  explicit FakeHost(platform::Clock& clock) : clock_(clock) {}
  std::atomic<bool> online{false}, keyBusy{false}, encoder{false}, broken{false};
  std::string called = "Ideas Recorder Test";
  std::string name() override { return called; }
  int battery() override { return 87; }
  std::vector<std::string> stations() override { return {"Example One", "Example Two", "Example Three", "Example \"Four\""}; }
  int station() override { std::lock_guard l(m_); return station_; }
  bool setStation(int n) override { std::lock_guard l(m_); return !broken && (station_ = n, true); }
  std::string perspective() override { std::lock_guard l(m_); return perspective_; }
  bool setPerspective(std::string_view p) override { std::lock_guard l(m_); return !broken && (perspective_ = p, true); }
  model::Language language() override { std::lock_guard l(m_); return language_; }
  bool setLanguage(model::Language n) override { std::lock_guard l(m_); return !broken && (language_ = n, true); }
  services::KeyState key() override {
    std::lock_guard l(m_);
    services::KeyState k;
    k.configured = !key_.empty();
    if (k.configured) k.hint = key_.substr(key_.size() - 4);
    if (checkedAt_ && clock_.ms() >= checkedAt_) k.status = key_.find("bad") == std::string::npos ? "working" : "invalid", k.checked = 1893553445;
    else k.checking = checkedAt_ != 0;
    return k;
  }
  bool setKey(std::string_view k) override { std::lock_guard l(m_); return !broken && (key_ = k, checkedAt_ = 0, true); }
  services::KeyCheck checkKey() override {
    std::lock_guard l(m_);
    if (key_.empty()) return services::KeyCheck::NoKey;
    if (keyBusy) return services::KeyCheck::Busy;
    return checkedAt_ = clock_.ms() + 1500, services::KeyCheck::Started;
  }
  bool makesInsights(const model::Note& n) override { return online && n.text != model::TextState::Failed && n.text != model::TextState::NoSpeech; }
  services::Origin origin(const model::Note& n) override {
    if (n.text != model::TextState::Done) return {};
    return {"example-model+other-model", "de,en", "example-formatter", n.formatted ? "" : "too short", 0.0004};
  }
  bool compactComing(uint32_t) override { return encoder; }
  bool inUse(uint32_t n, bool) override { std::lock_guard l(m_); return used_.count(n) > 0; }
  void sync(services::SyncEvent e, uint32_t n) override { std::lock_guard l(m_); events_ += "SDXR"[int(e)] + std::to_string(n) + " "; }
  void use(uint32_t n, bool on) { std::lock_guard l(m_); if (on) used_.insert(n); else used_.erase(n); }
  std::string keyNow() { std::lock_guard l(m_); return key_; }
  std::string events() { std::lock_guard l(m_); return events_; }   // Started, Delivered, stopped (X), Removed
 private:
  platform::Clock& clock_;
  std::mutex m_;
  int station_ = 1;
  std::string perspective_ = "classic", key_, events_;
  model::Language language_ = model::Language::English;
  int64_t checkedAt_ = 0;
  std::set<uint32_t> used_;
};

}  // namespace support
