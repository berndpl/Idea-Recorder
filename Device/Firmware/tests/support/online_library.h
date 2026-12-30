// A note library in memory for the online tests. Recordings are calculated, not stored, so an hour costs nothing.
#pragma once
#include <algorithm>
#include <cstring>
#include <map>
#include <mutex>
#include <set>

#include "core/online/split.h"
#include "services/library.h"

namespace standin {

// Invented sound with a countable mark: every second begins with its own number as 24 loud samples (one per
// bit), then "speech" until 0.7 s, then a pause. `quiet` false leaves the pauses out.
inline int16_t speech(uint32_t i, bool quiet = true) {
  const uint32_t second = i / 16000, at = i % 16000;
  if (at < 24) return int16_t((second >> at & 1) ? 20000 : -20000);
  const uint32_t h = (i * 2654435761u) >> 16;
  if (quiet && at >= 11200) return int16_t(int(h % 41) - 20);
  return int16_t(int(h % 12001) - 6000);
}

enum class Sound : uint8_t { Speech, Relentless, Damaged };

class SoundReader : public services::Reader {
 public:
  SoundReader(uint32_t samples, Sound s, int& open) : samples_(samples), sound_(s), open_(open), head_(online::waveHeader(samples)) { open_++; }
  ~SoundReader() override { open_--; }
  uint32_t size() const override { return 44 + samples_ * 2; }
  bool seek(uint32_t o) override { return at_ = o, o <= size(); }
  int read(void* data, size_t size_in) override {
    if (sound_ == Sound::Damaged) return -1;
    auto* out = static_cast<uint8_t*>(data);
    const size_t n = std::min(size_in, size_t(size() - at_));
    for (size_t k = 0; k < n; k++, at_++) {
      if (at_ < 44) { out[k] = uint8_t(head_[at_]); continue; }
      const uint32_t b = at_ - 44;
      if (!(b & 1) || k == 0) last_ = speech(b / 2, sound_ == Sound::Speech);
      out[k] = uint8_t(uint16_t(last_) >> (b & 1 ? 8 : 0));
    }
    return int(n);
  }
 private:
  uint32_t samples_, at_ = 0;
  Sound sound_;
  int& open_;
  std::string head_;
  int16_t last_ = 0;
};
class TextReader : public services::Reader {
 public:
  explicit TextReader(std::string s) : s_(std::move(s)) {}
  uint32_t size() const override { return uint32_t(s_.size()); }
  bool seek(uint32_t o) override { return at_ = o, o <= s_.size(); }
  int read(void* data, size_t n) override {
    n = std::min(n, s_.size() - at_);
    std::memcpy(data, s_.data() + at_, n);
    return at_ += n, int(n);
  }
 private:
  std::string s_;
  size_t at_ = 0;
};

class Library : public services::Library {
 public:
  using Part = services::Part;
  using Note = model::Note;
  std::map<uint32_t, Note> notes;
  std::map<uint32_t, Sound> sounds;
  std::map<std::pair<uint32_t, int>, std::string> texts;
  std::map<std::string, std::string> blobs;
  std::set<uint32_t> hidden;
  std::vector<std::string> journal;               // the order of everything written
  services::CardState card = services::CardState::Ready;
  int open_readers = 0;
  bool refuseText = false;

  Note& add(uint32_t number, uint32_t seconds, Sound s = Sound::Speech) {
    Note n;
    n.number = number, n.created = 1'900'000'000 + number, n.samples = seconds * 16000, n.audioBytes = 44 + n.samples * 2;
    sounds[number] = s, changes++;
    return notes[number] = n;
  }
  std::string text(uint32_t n, Part p = Part::Text) { const auto i = texts.find({n, int(p)}); return i == texts.end() ? "" : i->second; }

  services::CardState open() override { return card; }
  void close() override {}
  services::CardState state() override { return card; }
  uint32_t count() override { return uint32_t(notes.size() - hidden.size()); }
  uint32_t revision() override { return changes; }
  bool list(uint32_t from, uint32_t many, std::vector<Note>& out) override {
    for (auto i = notes.rbegin(); i != notes.rend() && many; ++i) {
      if (hidden.count(i->first)) continue;
      if (from) { from--; continue; }
      out.push_back(i->second), many--;
    }
    return true;
  }
  bool find(uint32_t n, Note& out, uint32_t*) override {
    const auto i = notes.find(n);
    if (i == notes.end() || hidden.count(n)) return false;
    return out = i->second, true;
  }
  std::unique_ptr<services::Recording> record(int64_t) override { return nullptr; }
  bool enoughSpace() override { return true; }
  std::unique_ptr<services::Reader> read(uint32_t n, Part p) override {
    if (!notes.count(n)) return nullptr;
    if (p == Part::Audio) return std::make_unique<SoundReader>(notes[n].samples, sounds[n], open_readers);
    const auto i = texts.find({n, int(p)});
    return i == texts.end() ? nullptr : std::make_unique<TextReader>(i->second);
  }
  bool readText(uint32_t n, Part p, std::string& out, size_t limit) override {
    const auto i = texts.find({n, int(p)});
    return i != texts.end() && i->second.size() <= limit && (out = i->second, true);
  }
  bool writeText(uint32_t n, Part p, std::string_view t) override {
    if (!notes.count(n) || refuseText) return false;
    static const char* const names[] = {"audio", "compact", "text", "formatted", "insights", "moments"};
    journal.push_back(std::string(names[int(p)]) + " " + std::to_string(n));
    return texts[{n, int(p)}] = std::string(t), true;
  }
  bool update(const Note& n) override {
    if (!notes.count(n.number)) return false;
    journal.push_back("row " + std::to_string(n.number) + " " + std::to_string(int(n.text)));
    return notes[n.number] = n, true;
  }
  bool hide(uint32_t n, bool h) override { return h ? (void)hidden.insert(n) : (void)hidden.erase(n), changes++, true; }
  services::Removal remove(uint32_t n, const int64_t*) override {
    if (open_readers) return services::Removal::Busy;
    changes++, hidden.erase(n);
    return notes.erase(n) ? services::Removal::Done : services::Removal::NotFound;
  }
  services::Removal removeAll(uint32_t) override { return services::Removal::Failed; }
  bool eraseEverything() override { return false; }
  bool usage(services::Usage&) override { return false; }
  std::vector<services::Screenshot> screenshots() override { return {}; }
  std::unique_ptr<services::Reader> readScreenshot(const std::string&) override { return nullptr; }
  bool saveScreenshot(const std::string&, const uint8_t*, size_t) override { return false; }
  uint32_t nextScreenshot() override { return 0; }
  bool loadBlob(const char* name, std::string& out, size_t limit) override {
    const auto i = blobs.find(name);
    return i != blobs.end() && i->second.size() <= limit && (out = i->second, true);
  }
  bool saveBlob(const char* name, std::string_view d) override { return blobs[name] = std::string(d), true; }

 private:
  uint32_t changes = 1;
};

}  // namespace standin
