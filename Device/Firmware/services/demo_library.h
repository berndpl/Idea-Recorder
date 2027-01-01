// What the Recorder shows: the notes on the card, or in Demo invented ones, so that a video shows none of the owner's
// notes. The owner's notes stay untouched, and sync, online work and MP3 copies keep using the card directly. What is
// deleted or recorded in Demo is kept in two private files on the card, so that it lasts through sleep; switching Demo
// off empties them.
#pragma once
#include <atomic>
#include <map>
#include <memory>
#include <string>

#include "services/library.h"

namespace services {

class DemoLibrary final : public Library {
 public:
  DemoLibrary(platform::Board& board, Library& card);
  ~DemoLibrary() override;
  // On: the invented notes, dated around `nowUtc` (0: no dates). Off: the owner's notes, and nothing of Demo kept.
  void setDemo(bool on, int64_t nowUtc);
  // Demo again after sleep or a restart, as it was left; the invented notes if what was kept cannot be read.
  void resume(int64_t nowUtc);
  bool demo() const { return demo_; }

  CardState open() override { return card_.open(); }
  void close() override { card_.close(); }
  bool closeForDiskMode() override { return card_.closeForDiskMode(); }
  CardState state() override { return card_.state(); }
  platform::CardInfo card() override { return card_.card(); }
  bool tidy() override { return card_.tidy(); }
  bool usage(Usage& out) override { return card_.usage(out); }
  std::vector<Screenshot> screenshots() override { return card_.screenshots(); }
  std::unique_ptr<Reader> readScreenshot(const std::string& name) override { return card_.readScreenshot(name); }
  bool saveScreenshot(const std::string& name, const uint8_t* data, size_t size) override { return card_.saveScreenshot(name, data, size); }
  uint32_t nextScreenshot() override { return card_.nextScreenshot(); }
  bool loadBlob(const char* name, std::string& out, size_t limit) override { return card_.loadBlob(name, out, limit); }
  bool saveBlob(const char* name, std::string_view data) override { return card_.saveBlob(name, data); }

  uint32_t count() override;
  uint32_t revision() override;
  bool list(uint32_t from, uint32_t count, std::vector<model::Note>& out) override;
  bool find(uint32_t number, model::Note& out, uint32_t* position = nullptr) override;
  std::unique_ptr<Recording> record(int64_t createdUtc) override;
  bool enoughSpace() override;
  std::unique_ptr<Reader> read(uint32_t number, Part part) override;
  bool readText(uint32_t number, Part part, std::string& out, size_t limit = 1 << 20) override;
  bool writeText(uint32_t number, Part part, std::string_view text) override;
  std::unique_ptr<Writer> writeCompact(uint32_t number) override;
  bool update(const model::Note& note) override;
  bool hide(uint32_t number, bool hidden) override;
  Removal remove(uint32_t number, const int64_t* createdUtc = nullptr) override;
  Removal removeAll(uint32_t last = UINT32_MAX) override;
  bool eraseEverything() override;                 // refused in Demo: it would be about the owner's card

  static constexpr uint32_t kFirst = 9001;         // invented notes are numbered from here
  static constexpr uint32_t kTapeSamples = 60 * 16000;   // the sound of the latest recording in Demo; later ones are silent

 private:
  struct Entry { model::Note note; std::string parts[6]; int readers = 0; bool hidden = false; };
  class Tape;
  class Open;
  void invent(int64_t now);
  std::vector<uint32_t> order() const;             // newest first
  std::string pack() const;                        // under lock_
  bool unpack(std::string_view data);              // under lock_
  void save();                                     // the notes, not under lock_
  void saveTape();                                 // the latest recording's sound, not under lock_
  static constexpr const char* kNotesFile = "demo";
  static constexpr const char* kTapeFile = "demotape";

  platform::Board& board_;
  Library& card_;
  std::unique_ptr<platform::Mutex> lock_;
  std::atomic<bool> demo_{false};
  std::map<uint32_t, Entry> notes_;
  uint32_t revision_ = 1;
  int16_t* tape_ = nullptr;                        // external memory, taken once and kept
  uint32_t tapeNote_ = 0, tapeSamples_ = 0;
  bool recording_ = false;
};

}  // namespace services
