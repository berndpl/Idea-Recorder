// Notes in memory, for tests of the links. Every text is invented. It keeps the promises of services/library.h
// that the links rely on: a Reader holds its note, hidden notes are left out, the revision follows each change.
#pragma once
#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>

#include "core/model/insights_json.h"
#include "services/library.h"

namespace support {

class FakeLibrary : public services::Library {
 public:
  struct Entry { model::Note note; std::string parts[6]; int readers = 0; bool hidden = false; };
  std::atomic<services::CardState> card{services::CardState::Ready};
  std::atomic<bool> unreadableRows{false}, unreadableParts{false}, removeFails{false};
  std::atomic<int> cutReads{-1};                     // reads that still work, then every one fails; -1: all work

  static std::string wav(uint32_t samples, uint32_t seed) {
    std::string s = "RIFF....WAVEfmt ";
    const auto put = [&](uint32_t v, int n) { for (int i = 0; i < n; i++) s += char(v >> 8 * i & 255); };
    put(16, 4), put(1, 2), put(1, 2), put(16000, 4), put(32000, 4), put(2, 2), put(16, 2), s += "data", put(samples * 2, 4);
    const uint32_t riff = 36 + samples * 2;
    for (int i = 0; i < 4; i++) s[size_t(4 + i)] = char(riff >> 8 * i & 255);
    for (uint32_t i = 0; i < samples; i++) seed = seed * 1103515245 + 12345, put(seed >> 16 & 0xffff, 2);
    return s;
  }
  static model::Insights insights(const std::string& title) {
    model::Insights in;
    in.title = title, in.topic = "Garden", in.center = "Garden plan", in.madeBy = "example-model";
    in.takeaways = {"Plant \"two\" rows", "Water early"}, in.branches = {"Seeds", "Tools", "Zeit \xc3\xbc" "bung"};
    in.cost = 0.0125;
    in.mark = model::Mark{"A watering can", {{3, {20, 30, 90, 100}}, {3, {14, 186, 186, 14, 60, 60}}}, {{40, 50, 4}}};
    model::Actions a;
    a.category = "tasks", a.tasks = {{"Buy seeds", "Saturday"}}, a.groceries = {{"Beans", ""}}, a.places = {{"Garden shop", "garden shop, Example Town"}};
    a.writing = model::Writing{"email", "Hello", "Neighbors", "Dear all", {"One", "Two"}};
    a.meeting = model::Meeting{"Planting day", "", {"Ada"}, {"Beds"}, {"Who brings tools?"}};
    in.actions = a;
    in.reflection = model::Reflection{"You planned a garden.", "It is about time.", "What comes first?", "classic", "example-model", {"Draw a map"}, 0.002};
    return in;
  }
  // full: every optional member. Otherwise only what a note always has.
  void add(uint32_t number, int64_t created, bool full, uint32_t samples = 1600) {
    std::lock_guard l(m_);
    Entry e;
    e.note.number = number, e.note.created = created, e.note.samples = samples;
    part(e, services::Part::Audio) = wav(samples, number);
    e.note.audioBytes = uint32_t(part(e, services::Part::Audio).size());
    if (full) {
      e.note.text = model::TextState::Done, e.note.insights = e.note.formatted = e.note.moments = true;
      part(e, services::Part::Moments) = "1000,2450";
      part(e, services::Part::Text) = "Note " + std::to_string(number) + ": plant two rows.\nGr\xc3\xbc\xc3\x9f" "e \xf0\x9f\x8c\xb1";
      part(e, services::Part::Formatted) = "# Garden\n\n- plant two rows of note " + std::to_string(number) + "\n";
      part(e, services::Part::Insights) = model::toJson(insights("Garden plan " + std::to_string(number)));
    }
    notes_[number] = std::move(e), revision_++;
  }
  template <class F> void change(uint32_t number, F&& f) { std::lock_guard l(m_); f(notes_.at(number)); revision_++; }
  static std::string& part(Entry& e, services::Part p) { return e.parts[int(p)]; }
  void clear() { std::lock_guard l(m_); notes_.clear(), revision_++; }
  void addScreenshot(const std::string& name, std::string data) { std::lock_guard l(m_); shots_[name] = std::move(data); }

  services::CardState open() override { return card; }
  void close() override {}
  services::CardState state() override { return card; }
  uint32_t count() override { std::lock_guard l(m_); return uint32_t(order().size()); }
  uint32_t revision() override { return revision_; }
  bool list(uint32_t from, uint32_t count, std::vector<model::Note>& out) override {
    std::lock_guard l(m_);
    if (unreadableRows || card == services::CardState::Missing) return false;
    const auto all = order();
    for (size_t i = from; i < all.size() && i < size_t(from) + count; i++) out.push_back(notes_.at(all[i]).note);
    return true;
  }
  bool find(uint32_t number, model::Note& out, uint32_t* position = nullptr) override {
    std::lock_guard l(m_);
    const auto all = order();
    const auto at = std::find(all.begin(), all.end(), number);
    if (card == services::CardState::Missing || at == all.end()) return false;
    if (position) *position = uint32_t(at - all.begin());
    return out = notes_.at(number).note, true;
  }
  std::unique_ptr<services::Recording> record(int64_t) override { return nullptr; }
  bool enoughSpace() override { return true; }
  std::unique_ptr<services::Reader> read(uint32_t number, services::Part p) override {
    std::lock_guard l(m_);
    if (unreadableParts || !notes_.count(number)) return nullptr;
    Entry& e = notes_.at(number);
    if (part(e, p).empty()) return nullptr;
    return e.readers++, std::make_unique<Open>(*this, part(e, p), number);
  }
  bool readText(uint32_t number, services::Part p, std::string& out, size_t limit) override {
    std::lock_guard l(m_);
    if (unreadableParts || !notes_.count(number)) return false;
    const std::string& s = part(notes_.at(number), p);
    return !s.empty() && s.size() <= limit && (out = s, true);
  }
  bool writeText(uint32_t, services::Part, std::string_view) override { return false; }
  bool update(const model::Note& n) override { std::lock_guard l(m_); return notes_.count(n.number) && (notes_[n.number].note = n, revision_++, true); }
  bool hide(uint32_t n, bool h) override { std::lock_guard l(m_); return notes_.count(n) && (notes_[n].hidden = h, revision_++, true); }
  services::Removal remove(uint32_t n, const int64_t* created) override {
    std::lock_guard l(m_);
    const auto at = notes_.find(n);
    if (at == notes_.end()) return services::Removal::NotFound;
    if (created && *created != at->second.note.created) return services::Removal::Changed;
    if (at->second.readers) return services::Removal::Busy;
    if (removeFails) return services::Removal::Failed;
    notes_.erase(at), revision_++;
    return services::Removal::Done;
  }
  services::Removal removeAll(uint32_t) override { clear(); return services::Removal::Done; }
  bool eraseEverything() override { clear(); return true; }
  bool usage(services::Usage& u) override {
    std::lock_guard l(m_);
    u.total = 32000000000, u.free = 31000000000;
    for (auto& [n, e] : notes_) for (int i = 0; i < 6; i++) u.parts[i] += e.parts[i].size(), (i ? u.generated : u.recordings) += e.parts[i].size();
    for (auto& [n, s] : shots_) u.screenshots += s.size();
    return !unreadableRows;
  }
  std::vector<services::Screenshot> screenshots() override {
    std::lock_guard l(m_);
    std::vector<services::Screenshot> out;
    for (auto& [n, s] : shots_) out.push_back({n, uint32_t(s.size())});
    return out;
  }
  std::unique_ptr<services::Reader> readScreenshot(const std::string& name) override {
    std::lock_guard l(m_);
    return shots_.count(name) ? std::make_unique<Open>(*this, shots_[name], 0) : nullptr;
  }
  bool saveScreenshot(const std::string&, const uint8_t*, size_t) override { return false; }
  uint32_t nextScreenshot() override { return 1; }
  bool loadBlob(const char*, std::string&, size_t) override { return false; }
  bool saveBlob(const char*, std::string_view) override { return false; }

 private:
  class Open : public services::Reader {
   public:
    Open(FakeLibrary& l, std::string s, uint32_t n) : lib_(l), s_(std::move(s)), number_(n) {}
    ~Open() override { std::lock_guard l(lib_.m_); if (const auto at = lib_.notes_.find(number_); at != lib_.notes_.end()) at->second.readers--; }
    uint32_t size() const override { return uint32_t(s_.size()); }
    bool seek(uint32_t o) override { return o <= s_.size() && (at_ = o, true); }
    int read(void* d, size_t n) override {
      if (lib_.cutReads == 0) return -1;
      if (lib_.cutReads > 0) lib_.cutReads--;
      n = std::min(n, s_.size() - at_);
      std::copy_n(s_.data() + at_, n, static_cast<char*>(d));
      return at_ += n, int(n);
    }
   private:
    FakeLibrary& lib_;
    const std::string s_;
    const uint32_t number_;
    size_t at_ = 0;
  };
  std::vector<uint32_t> order() const {               // newest first; numbers only ever grow
    std::vector<uint32_t> out;
    for (auto at = notes_.rbegin(); at != notes_.rend(); ++at) if (!at->second.hidden) out.push_back(at->first);
    return out;
  }
  std::mutex m_;
  std::map<uint32_t, Entry> notes_;
  std::map<std::string, std::string> shots_;
  std::atomic<uint32_t> revision_{1};
};

}  // namespace support
