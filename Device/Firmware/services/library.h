// The notes on the card. The only code that knows folders and file names (REQ-STO-4).
// Safe to call from any task; no call holds its lock while a large file is read or written.
#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/model/note.h"
#include "platform/platform.h"

namespace services {

enum class CardState : uint8_t {
  Ready,
  Missing,      // none, unreadable, or not FAT32: ask for a card, change nothing on it
  Foreign,      // holds another version's notes: ask for a different card, change nothing on it
  ReadOnly,     // notes can be read; recording must fail with a visible message
};
enum class Part : uint8_t { Audio, Compact, Text, Formatted, Insights, Moments };
enum class Removal : uint8_t { Done, NotFound, Changed, Busy, Failed };

struct Usage {
  uint64_t total = 0, free = 0;
  uint64_t recordings = 0, generated = 0, screenshots = 0, other = 0;
  uint64_t parts[6] = {};       // by Part
};
struct Screenshot { std::string name; uint32_t size = 0; };

// A finished file opened for reading. While it lives, its note cannot be removed.
class Reader {
 public:
  virtual ~Reader() = default;
  virtual uint32_t size() const = 0;
  virtual bool seek(uint32_t offset) = 0;
  virtual int read(void* data, size_t size) = 0;   // bytes, 0 at the end, -1 on an error
};
// A new file, written piece by piece. It appears only with finish(); destroying it earlier leaves nothing.
class Writer {
 public:
  virtual ~Writer() = default;
  virtual bool append(const void* data, size_t size) = 0;
  virtual bool finish() = 0;
};
// One recording in progress. The file on the card is valid after every checkpoint.
class Recording {
 public:
  virtual ~Recording() = default;                  // destroying it without a call below discards it
  virtual uint32_t number() const = 0;
  virtual bool append(const int16_t* samples, size_t count) = 0;
  virtual bool checkpoint() = 0;                   // at least every 5 s (REQ-REC-3)
  virtual uint64_t freeBytes() = 0;                // kept, not scanned. If the card's own number is not sure,
                                                   // 4 MB are confirmed by a short look, and at most one full scan
  // A waveform already in `note` is kept; without one it is drawn from the file. Everything else is filled in.
  virtual bool finish(const std::vector<uint32_t>& momentsMs, model::Note& note) = 0;
  virtual bool finishFailed(model::Note& note) = 0;  // keeps what can be read, without Moments
  virtual bool discard() = 0;
};

class Library {
 public:
  virtual ~Library() = default;
  // Mounts the card and repairs what a power cut left behind. Reads the list only, not every note.
  virtual CardState open() = 0;
  virtual void close() = 0;
  virtual bool closeForDiskMode() { return false; }
  virtual CardState state() = 0;                   // Missing as soon as an access failed for good
  virtual platform::CardInfo card() { return {}; }  // for the Storage page

  // Position 0 is the newest. Hidden notes are left out everywhere.
  virtual uint32_t count() = 0;
  virtual uint32_t revision() = 0;                 // changes with every change of the list
  virtual bool list(uint32_t from, uint32_t count, std::vector<model::Note>& out) = 0;  // false: could not be read
  virtual bool find(uint32_t number, model::Note& out, uint32_t* position = nullptr) = 0;

  virtual std::unique_ptr<Recording> record(int64_t createdUtc) = 0;  // null: no space, or not writable
  virtual bool enoughSpace() = 0;                  // REQ-REC-2: 10 MB

  virtual std::unique_ptr<Reader> read(uint32_t number, Part part) = 0;  // null if absent
  // False if absent, damaged or longer than `limit`. Moments are milliseconds: "1000,2450".
  // Text also sets state and preview; the title comes from update(), and is empty after a lost list was rebuilt.
  virtual bool readText(uint32_t number, Part part, std::string& out, size_t limit = 1 << 20) = 0;
  // Old or new after a power cut, never a damaged mix (REQ-STO-2). Also updates the row.
  virtual bool writeText(uint32_t number, Part part, std::string_view text) = 0;
  virtual std::unique_ptr<Writer> writeCompact(uint32_t) { return nullptr; }   // the MP3 copy; finish() fails if there is one
  virtual bool update(const model::Note& note) = 0;  // state, retry time, title and other row values

  virtual bool hide(uint32_t number, bool hidden) = 0;  // the Undo window; not kept over a restart
  // createdUtc: null means "whatever it is". Busy if a Reader or a recording holds the note.
  virtual Removal remove(uint32_t number, const int64_t* createdUtc = nullptr) = 0;
  // Notes only, up to and with this number: what was recorded after the question was answered stays.
  virtual Removal removeAll(uint32_t last = UINT32_MAX) = 0;
  virtual bool eraseEverything() = 0;              // REQ-SEC-6: all this firmware created, nothing else

  // Call while nothing else is going on: one step of postponed work (freeing the space of long recordings,
  // counting the free space of a new card). Reads at most 16 KB or writes one transaction. True if more is left.
  // Also looks whether the card is still there: with one call every few seconds, state() notices a removal.
  virtual bool tidy() { return false; }

  virtual bool usage(Usage& out) = 0;              // from kept totals, no scan
  virtual std::vector<Screenshot> screenshots() = 0;
  virtual std::unique_ptr<Reader> readScreenshot(const std::string& name) = 0;
  virtual bool saveScreenshot(const std::string& name, const uint8_t* data, size_t size) = 0;
  virtual uint32_t nextScreenshot() = 0;           // a counter that never repeats

  // Small private files: battery history, unfinished online work. Replaced as safely as text.
  virtual bool loadBlob(const char* name, std::string& out, size_t limit) = 0;
  virtual bool saveBlob(const char* name, std::string_view data) = 0;
};

// One at a time: FatFs works with a single card.
std::unique_ptr<Library> makeLibrary(platform::Board& board);

}  // namespace services
