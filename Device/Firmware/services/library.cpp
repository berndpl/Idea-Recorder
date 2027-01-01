#include "services/library.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <new>

#include "core/audio/wav.h"
#include "core/model/screenshot_name.h"
#include "services/library_disk.h"
#include "services/library_foreign.h"
#include "services/library_format.h"

// Layout of the card:
//   /RECORDER/CARD.DAT                 marker and journal (library_disk)
//   /RECORDER/DATA/STATE1.DAT, STATE2.DAT   counters and totals, twice
//   /RECORDER/DATA/ALIVE.DAT           one bit per number: does the note exist
//   /RECORDER/DATA/N00012/ROWS.DAT     list lines of the notes 1200 to 1299, one sector each
//   /RECORDER/DATA/N00012/00001234.WAV and .MP3 .TXT .MD .INS .MOM
//   /RECORDER/DATA/SHOTS/S00000/screenshot-0012-....png
//   /RECORDER/DATA/PRIVATE/...         battery history, unfinished online work
//   /RECORDER/DATA/TRASH/...           unfinished and removed files; emptied at the next start
// Names are 8.3 where possible: one folder entry each, so a folder of a hundred notes is a few sectors.
// Everything but the WAV files can be rebuilt from them.

namespace services {
namespace {

using model::Note;
using model::TextState;
using platform::Lock;

constexpr uint64_t kStartBytes = 10'000'000;      // REQ-REC-2. Decimal: 10 MB free is enough by either meaning.
constexpr uint64_t kEnoughToGoOn = 4'000'000;     // above the limits at which the recorder ends a recording
constexpr uint64_t kReserve = 512 * 1024;         // texts leave this much, so that saving a recording never lacks room
constexpr size_t kStage = 16 * 1024;              // half a second of sound per write
constexpr uint32_t kCheckpoint = 4 * 16000;       // samples; one second less than allowed, for a slow card
constexpr uint32_t kMostNumbers = 1'000'000;      // 125 KB of bits. A hundred notes a day for 27 years.
constexpr uint32_t kFolder = 100;                 // notes in one folder
constexpr uint32_t kFreeRuns = 16;                // sectors of the FAT one removal may change
constexpr uint32_t kEnough = 20;                  // sectors after which a transaction with many steps is closed
constexpr size_t kPiece = 32 * 1024;              // longest transfer under the lock
constexpr uint32_t kBitsPerSector = kAliveBytes * 8;

constexpr const char* kEnds[6] = {"WAV", "MP3", "TXT", "MD", "INS", "MOM"};
constexpr char kDataDir[] = "/RECORDER/DATA", kTrashDir[] = "/RECORDER/DATA/TRASH", kShotsDir[] = "/RECORDER/DATA/SHOTS",
               kPrivateDir[] = "/RECORDER/DATA/PRIVATE", kAliveFile[] = "/RECORDER/DATA/ALIVE.DAT";
constexpr const char* kStateFiles[2] = {"/RECORDER/DATA/STATE1.DAT", "/RECORDER/DATA/STATE2.DAT"};

struct Path {
  char text[128];
  operator const char*() const { return text; }
};
Path folderPath(uint32_t folder) {
  Path p;
  std::snprintf(p.text, sizeof p.text, "%s/N%05u", kDataDir, unsigned(folder));
  return p;
}
Path rowsPath(uint32_t folder) {
  Path p;
  std::snprintf(p.text, sizeof p.text, "%s/N%05u/ROWS.DAT", kDataDir, unsigned(folder));
  return p;
}
Path partPath(uint32_t number, Part part) {
  Path p;
  std::snprintf(p.text, sizeof p.text, "%s/N%05u/%08u.%s", kDataDir, unsigned(number / kFolder), unsigned(number), kEnds[int(part)]);
  return p;
}
Path trashPath(char kind, uint32_t id) {
  Path p;
  std::snprintf(p.text, sizeof p.text, "%s/%c%07u.TMP", kTrashDir, kind, unsigned(id % 10'000'000));
  return p;
}
Path inside(const char* folder, const char* name) {
  Path p;
  // Our own names are short. A longer one is someone else's; a cut one could mean a different file.
  if (size_t(std::snprintf(p.text, sizeof p.text, "%s/%s", folder, name)) >= sizeof p.text) std::strcpy(p.text, "/?");
  return p;
}
bool trashName(std::string_view s) { return s.size() == 12 && s.ends_with(".TMP") && (s[0] == 'W' || s[0] == 'X'); }
// Reads "<letter><digits>" or "<digits>.<ending>" as this library writes them.
bool readDigits(const char*& s, int digits, uint32_t& out) {
  out = 0;
  for (int i = 0; i < digits; i++, s++) {
    if (*s < '0' || *s > '9') return false;
    out = out * 10 + uint32_t(*s - '0');
  }
  return true;
}
bool folderName(const char* s, char letter, uint32_t& number) {
  return *s++ == letter && readDigits(s, 5, number) && !*s;
}
bool partName(const char* s, uint32_t& number, Part& part) {
  if (!readDigits(s, 8, number) || *s++ != '.') return false;
  for (int i = 0; i < 6; i++) if (!std::strcmp(s, kEnds[i])) { part = Part(i); return number != 0; }
  return false;
}
bool screenshotName(const std::string& s, uint32_t& counter) {
  if (!model::validScreenshotName(s)) return false;
  uint64_t v = 0;
  for (const char* c = s.c_str() + std::strlen("screenshot-"); *c >= '0' && *c <= '9'; c++) v = std::min<uint64_t>(v * 10 + uint64_t(*c - '0'), UINT32_MAX);
  counter = uint32_t(v);
  return true;
}
bool privateName(const char* s) {
  const size_t n = std::strlen(s);
  return n && n <= 40 && s[0] != '.' && s[n - 1] != '.' && std::all_of(s, s + n, [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_';
  });
}
bool raw(Part p) { return p == Part::Audio || p == Part::Compact; }   // stored without our header

class TextReader final : public Reader {
 public:
  explicit TextReader(std::string text) : text_(std::move(text)) {}
  uint32_t size() const override { return uint32_t(text_.size()); }
  bool seek(uint32_t offset) override { at_ = std::min<size_t>(offset, text_.size()); return offset <= text_.size(); }
  int read(void* data, size_t size) override {
    size = std::min(size, text_.size() - at_);
    std::memcpy(data, text_.data() + at_, size);
    at_ += size;
    return int(size);
  }
 private:
  std::string text_;
  size_t at_ = 0;
};

class LibraryImpl final : public Library {
 public:
  explicit LibraryImpl(platform::Board& board) : tasks_(board.tasks()), disk_(board), lock_(board.tasks().mutex()) {
    stage_ = static_cast<uint8_t*>(board.allocate(kStage));
  }
  ~LibraryImpl() override { close(); }

  CardState open() override;
  void close() override { Lock l(*lock_); shut(); }
  bool closeForDiskMode() override {
    Lock l(*lock_);
    if (tape_ || writers_ || !held_.empty()) return false;
    shut();
    diskMode_ = true;
    return true;
  }
  CardState state() override { return state_; }
  uint32_t count() override { Lock l(*lock_); return usable() ? count_ - uint32_t(hidden_.size()) : 0; }
  uint32_t revision() override { return revision_; }
  bool list(uint32_t from, uint32_t count, std::vector<Note>& out) override;
  bool find(uint32_t number, Note& out, uint32_t* position) override;
  std::unique_ptr<Recording> record(int64_t createdUtc) override;
  bool enoughSpace() override { Lock l(*lock_); return state_ == CardState::Ready && disk_.atLeast(kStartBytes); }
  std::unique_ptr<Reader> read(uint32_t number, Part part) override;
  bool readText(uint32_t number, Part part, std::string& out, size_t limit) override;
  bool writeText(uint32_t number, Part part, std::string_view text) override;
  std::unique_ptr<Writer> writeCompact(uint32_t number) override;
  bool update(const Note& note) override;
  bool hide(uint32_t number, bool hidden) override;
  Removal remove(uint32_t number, const int64_t* createdUtc) override;
  Removal removeAll(uint32_t last) override;
  bool eraseEverything() override;
  bool tidy() override;
  bool usage(Usage& out) override;
  platform::CardInfo card() override { Lock l(*lock_); return usable() ? disk_.info() : platform::CardInfo{}; }
  std::vector<Screenshot> screenshots() override;
  std::unique_ptr<Reader> readScreenshot(const std::string& name) override;
  bool saveScreenshot(const std::string& name, const uint8_t* data, size_t size) override;
  uint32_t nextScreenshot() override;
  bool loadBlob(const char* name, std::string& out, size_t limit) override;
  bool saveBlob(const char* name, std::string_view data) override;

 private:
  class Tape;
  class FileReader;
  // Everything done while one lives is kept together by commit(), or undone.
  class Change {
   public:
    explicit Change(LibraryImpl& l) : l_(l), open_(l.begin()) {}
    ~Change() { if (open_) l_.rollback(); }
    Change(const Change&) = delete;
    Change& operator=(const Change&) = delete;
    explicit operator bool() const { return open_; }
    bool commit() { open_ = false; return l_.commit(); }
   private:
    LibraryImpl& l_;
    bool open_;
  };

  bool usable() const { return state_ == CardState::Ready || state_ == CardState::ReadOnly; }
  bool lookAfterCard() {                              // true while the card answers
    if (disk_.gone() && usable()) state_ = CardState::Missing, revision_++;
    return !disk_.gone();
  }
  void shut();
  CardState openLocked();
  bool loadLists();
  bool loadKept();
  bool loadAlive();
  bool rescan(bool trustOld);
  bool createLists();
  bool saveAlive(uint32_t sector);
  bool reserveBit(uint32_t n);
  bool begin();
  bool commit();
  void rollback();

  bool alive(uint32_t n) const { return n / 8 < alive_.size() && (alive_[n / 8] >> (n % 8) & 1); }
  void setAlive(uint32_t n, bool on);
  bool isHidden(uint32_t n) const { return std::find(hidden_.begin(), hidden_.end(), n) != hidden_.end(); }
  void unhide(uint32_t n) { std::erase(hidden_, n); }
  bool visible(uint32_t n) const { return alive(n) && !isHidden(n); }
  uint32_t at(uint32_t position) const;
  bool folderInUse(uint32_t folder) const;

  bool openRows(uint32_t folder, bool create);
  bool loadRow(uint32_t n, Note& out);
  void growRows(uint32_t n);                         // outside a transaction
  bool reserveRow(uint32_t n);                       // makes room for the line, without changing one that exists
  bool storeRow(uint32_t n, const Note* note);       // null clears it
  bool rowOf(uint32_t n, Note& out, bool& rebuilt);
  bool makeRow(uint32_t n, Note& out);
  void picture(uint32_t n, Note& out);

  bool removeFile(const char* path, uint64_t* total);
  bool dropNote(uint32_t n);
  bool trashStep();
  void emptyTrash();                                 // takes the lock for each step
  enum class Step : uint8_t { Done, More, Failed };
  Step eraseIn(const char* folder, int kind);
  bool eraseRest();
  bool adopt(uint32_t n, Note* out);
  bool held(uint32_t n) const { return std::any_of(held_.begin(), held_.end(), [n](const Held& h) { return h.number == n; }); }

  // A file being written under a name in the trash folder. Every call needs the lock.
  class NewFile {
   public:
    explicit NewFile(LibraryImpl& l) : l_(l), temp_(trashPath('W', l.nextTemp_++)) { l_.writers_++; }  // keeps trashStep() away
    ~NewFile() { if (!closed_) l_.writers_--; }
    bool piece(std::string_view a, std::string_view b);
    bool finish(std::string_view a, std::string_view b, const char* path, const char* folder, uint64_t* total,
                const std::function<bool()>& also);
    void close() { closed_ = true, l_.writers_--; }    // from here on what is left may be cleaned up
   private:
    bool add(std::string_view now);
    LibraryImpl& l_;
    const Path temp_;
    FIL file_{};
    bool started_ = false, closed_ = false;
  };
  class CopyWriter;
  size_t pieceBytes();
  bool replaceFile(const char* path, const char* folder, std::string_view head, std::string_view body, uint64_t* total,
                   const std::function<bool()>& also);
  enum class Load : uint8_t { Ok, Absent, Damaged, TooLong, Failed };
  Load loadPart(const char* path, std::string& out, size_t limit);
  void partLost(uint32_t n, Part part);

  platform::Tasks& tasks_;
  Disk disk_;
  std::unique_ptr<platform::Mutex> lock_;
  uint8_t* stage_ = nullptr;                         // sound on its way to the card; scratch while not recording
  std::atomic<CardState> state_{CardState::Missing};
  std::atomic<uint32_t> revision_{1};
  uint32_t mounted_ = 0;                             // counts openings, so that old Readers notice a changed card

  Kept kept_, savedKept_;
  uint32_t keptSector_[2] = {};
  std::vector<uint8_t> alive_;                       // a multiple of kAliveBytes
  std::vector<uint32_t> touched_;                    // numbers whose bit this transaction changed
  uint32_t count_ = 0;
  std::vector<uint32_t> hidden_;
  struct Held { uint32_t number; };
  std::vector<Held> held_;                           // one entry per open Reader; number 0 is a screenshot
  Tape* tape_ = nullptr;                             // the recording in progress
  FIL file_{}, rows_{};
  uint32_t rowsFolder_ = UINT32_MAX;
  bool trash_ = false, unsure_ = false, diskMode_ = false;
  uint32_t nextTemp_ = 0;
  int writers_ = 0;                                  // long texts being written, piece by piece
};

// ---- Recording ---------------------------------------------------------------------
class LibraryImpl::Tape final : public Recording {
 public:
  Tape(LibraryImpl& l, uint32_t number, int64_t created) : l_(l), number_(number), mounted_(l.mounted_), created_(created) {}
  ~Tape() override {
    if (!started_) return;                             // record() failed, and holds the lock
    if (!over_) discard();
    Lock l(*l_.lock_);
    if (l_.tape_ == this) l_.tape_ = nullptr;
  }
  uint32_t number() const override { return number_; }

  // Does not allocate. Takes the lock only when half a second has gathered.
  bool append(const int16_t* samples, size_t count) override {
    if (broken_ || over_) return false;
    while (count) {
      const size_t now = std::min(count, (kStage - staged_) / 2);
      std::memcpy(l_.stage_ + staged_, samples, now * 2);
      staged_ += now * 2, samples += now, count -= now;
      if (staged_ < kStage) continue;
      Lock l(*l_.lock_);
      if (!attached() || !flush(kStage)) return fail();
      if (written() - saved_ >= kCheckpoint && !save()) return fail();
    }
    return true;
  }
  bool checkpoint() override {
    if (broken_ || over_) return false;
    Lock l(*l_.lock_);
    // Whole sectors only: a sector the card already counts on is never written again.
    return (attached() && flush(staged_ / kBlock * kBlock) && save()) || fail();
  }
  uint64_t freeBytes() override {
    Lock l(*l_.lock_);
    if (!attached()) return 0;
    if (l_.disk_.freeCertain()) return l_.disk_.freeBytes();
    // The number on the card is someone else's and may be wrong either way. Make sure of what matters while
    // recording; if there is not that much, the exact number is known now.
    const bool enough = l_.disk_.atLeast(kEnoughToGoOn);
    if (!enough) l_.lookAfterCard();
    return enough && !l_.disk_.freeCertain() ? std::max(l_.disk_.freeBytes(), kEnoughToGoOn) : l_.disk_.freeBytes();
  }
  bool finish(const std::vector<uint32_t>& moments, Note& note) override {
    if (broken_ || over_) return false;
    Lock l(*l_.lock_);
    if (!attached() || !flush(staged_) || !save()) return fail();
    std::string text;
    for (uint32_t m : moments) text += (text.empty() ? "" : ",") + std::to_string(m);
    // Moments are a nicety: if they cannot be stored, the recording is saved without them (REQ-MOM-2).
    if (!store(note, text) && (text.empty() || !store(note, {}))) return fail();
    return true;
  }
  bool finishFailed(Note& note) override {
    if (over_) return false;
    Lock l(*l_.lock_);
    if (!attached()) { over_ = true; return false; }  // found and listed when the card is back
    if (!broken_ && !(flush(staged_) && save())) fail();
    over_ = true, l_.tape_ = nullptr;
    return l_.adopt(number_, &note);
  }
  bool discard() override {
    if (over_) return false;
    over_ = true;
    bool ok = false;
    {
      Lock l(*l_.lock_);
      if (l_.tape_ == this) l_.tape_ = nullptr;
      if (mounted_ != l_.mounted_) return false;
      if (pending_) l_.disk_.rollback();
      Change c(l_);
      if (!c) return false;
      l_.kept_.recording = 0;
      ok = l_.removeFile(partPath(number_, Part::Audio), nullptr) && c.commit();
    }
    l_.emptyTrash();
    return ok;
  }
  // Under the lock: makes everything written so far valid, so that another change can begin.
  bool settle() { return !pending_ || save() || fail(); }
  void detach() { broken_ = true; }
  void started() { over_ = false, started_ = true; }                 // the file is on the card: from now on it must be ended

  FIL file{};

 private:
  bool attached() const { return mounted_ == l_.mounted_ && l_.state_ == CardState::Ready && l_.tape_ == this; }
  uint32_t written() const { return uint32_t(f_size(&file) - kWavHeader) / 2; }      // samples in the file, saved or not
  bool fail() {
    if (pending_) l_.disk_.rollback(), pending_ = false;
    if (mounted_ == l_.mounted_) l_.lookAfterCard();
    broken_ = true;
    return false;
  }
  bool flush(size_t bytes) {
    if (!bytes) return true;
    if (!pending_ && !l_.disk_.begin()) return false;
    pending_ = true;
    UINT done = 0;
    l_.disk_.growing(true);
    const FRESULT r = f_write(&file, l_.stage_, bytes, &done);
    // An odd end (only in finish) waits in FatFs's own buffer: write it while the space is known to be ours.
    const bool ok = r == FR_OK && done == bytes && (bytes % kBlock == 0 || f_sync(&file) == FR_OK);
    l_.disk_.growing(false);
    if (!ok) {
      if (r == FR_OK || done) save();                 // keep what did reach the card
      return false;
    }
    staged_ -= bytes;
    std::memmove(l_.stage_, l_.stage_ + bytes, staged_);
    // A badly fragmented card can change many sectors of the FAT: do not let them pile up.
    return l_.disk_.used() < 12 || save();
  }
  bool save() {
    if (!pending_ && !l_.disk_.begin()) return false;
    pending_ = true;
    uint8_t head[kWavHeader];
    makeWavHeader(head, written(), created_);
    if (!l_.disk_.put(l_.disk_.sectorOf(file.obj.sclust), head) || f_sync(&file) != FR_OK || !l_.disk_.commit()) return false;
    pending_ = false, saved_ = written();
    return true;
  }
  bool store(Note& note, const std::string& moments) {
    Change c(l_);
    if (!c) return false;
    Note n;
    n.number = number_, n.created = created_, n.audioBytes = uint32_t(f_size(&file));
    n.samples = (n.audioBytes - kWavHeader) / 2;
    if (std::any_of(std::begin(note.wave), std::end(note.wave), [](uint8_t b) { return b != 0; })) {
      std::copy(std::begin(note.wave), std::end(note.wave), n.wave);
    } else {
      l_.picture(number_, n);
    }
    if (!moments.empty()) {
      uint8_t head[kPartHeader];
      packPart(head, moments);
      UINT a = 0, b = 0;
      FRESULT r = f_open(&l_.file_, partPath(number_, Part::Moments), FA_WRITE | FA_CREATE_ALWAYS);
      if (r == FR_OK) r = f_write(&l_.file_, head, sizeof head, &a);
      if (r == FR_OK) r = f_write(&l_.file_, moments.data(), moments.size(), &b);
      if (r == FR_OK) r = f_close(&l_.file_);
      if (r != FR_OK || a + b != sizeof head + moments.size()) return false;
      l_.kept_.parts[int(Part::Moments)] += a + b, n.moments = true;
    }
    if (!l_.storeRow(number_, &n)) return false;
    l_.setAlive(number_, true);
    l_.kept_.parts[int(Part::Audio)] += n.audioBytes;
    l_.kept_.recording = 0;
    if (!c.commit()) return false;
    over_ = true, l_.tape_ = nullptr, l_.revision_++;
    note = n;
    return true;
  }

  LibraryImpl& l_;
  const uint32_t number_, mounted_;
  const int64_t created_;
  size_t staged_ = 0;                                 // used by the recording task alone; everything else needs the lock,
  uint32_t saved_ = 0;                                // because other tasks save the recording before their own changes
  std::atomic<bool> broken_{false};                   // read without the lock too
  bool over_ = true, started_ = false, pending_ = false;
};

// ---- Reading long files -----------------------------------------------------------------
class LibraryImpl::FileReader final : public Reader {
 public:
  FileReader(LibraryImpl& l, uint32_t number) : l_(l), number_(number), mounted_(l.mounted_) { l_.held_.push_back({number}); }
  ~FileReader() override {
    Lock l(*l_.lock_);
    if (mounted_ != l_.mounted_) return;
    for (size_t i = 0; i < l_.held_.size(); i++) if (l_.held_[i].number == number_) { l_.held_.erase(l_.held_.begin() + long(i)); break; }
  }
  uint32_t size() const override { return uint32_t(f_size(&file)); }
  bool seek(uint32_t offset) override {
    Lock l(*l_.lock_);
    return offset <= size() && attached() && f_lseek(&file, offset) == FR_OK;
  }
  int read(void* data, size_t size) override {
    size_t all = 0;
    while (all < size) {
      Lock l(*l_.lock_);                              // let others in between two pieces
      UINT done = 0;
      const size_t want = std::min(size - all, kPiece);
      if (!attached() || f_read(&file, static_cast<uint8_t*>(data) + all, want, &done) != FR_OK) { l_.lookAfterCard(); return -1; }
      all += done;
      if (done < want) break;
    }
    return int(all);
  }
  FIL file{};
 private:
  bool attached() const { return mounted_ == l_.mounted_ && l_.usable(); }
  LibraryImpl& l_;
  const uint32_t number_, mounted_;
};

// ---- Transactions -------------------------------------------------------------------
bool LibraryImpl::begin() {
  if (state_ != CardState::Ready) return false;
  if (tape_ && !tape_->settle() && disk_.gone()) return false;
  if ((!disk_.journaled() && !disk_.prepare()) || (!keptSector_[0] && !createLists()) || !disk_.begin()) { lookAfterCard(); return false; }
  savedKept_ = kept_;
  touched_.clear();
  return true;
}
bool LibraryImpl::commit() {
  bool ok = true;
  uint8_t now[kBlock], before[kBlock];
  packKept(now, kept_), packKept(before, savedKept_);
  if (std::memcmp(now, before, kBlock)) ok = disk_.put(keptSector_[0], now) && disk_.put(keptSector_[1], now);
  uint32_t last = UINT32_MAX;
  for (size_t i = 0; ok && i < touched_.size(); i++) {
    const uint32_t s = touched_[i] / kBitsPerSector;
    if (s != last) ok = saveAlive(s), last = s;
  }
  if (ok && disk_.commit()) { lookAfterCard(); return true; }
  rollback();
  return false;
}
void LibraryImpl::rollback() {
  disk_.rollback();
  kept_ = savedKept_;
  for (size_t i = touched_.size(); i--;) {
    const uint32_t n = touched_[i];
    alive_[n / 8] ^= uint8_t(1 << (n % 8));
    count_ += alive(n) ? 1 : -1u;
  }
  touched_.clear();
  rowsFolder_ = UINT32_MAX;
  lookAfterCard();
}

// ---- Which notes exist ------------------------------------------------------------------
void LibraryImpl::setAlive(uint32_t n, bool on) {
  if (alive(n) == on) return;
  if (n / 8 >= alive_.size()) alive_.resize((n / kBitsPerSector + 1) * kAliveBytes);
  alive_[n / 8] ^= uint8_t(1 << (n % 8));
  count_ += on ? 1 : -1u;
  touched_.push_back(n);
}
uint32_t LibraryImpl::at(uint32_t position) const {
  for (size_t b = alive_.size(); b--;) {
    if (!alive_[b]) continue;
    uint32_t here = uint32_t(__builtin_popcount(alive_[b]));
    for (uint32_t h : hidden_) here -= h / 8 == b;
    if (position >= here) { position -= here; continue; }
    for (int i = 8; i--;) if (visible(uint32_t(b * 8) + uint32_t(i)) && !position--) return uint32_t(b * 8) + uint32_t(i);
  }
  return 0;
}
bool LibraryImpl::folderInUse(uint32_t folder) const {
  for (uint32_t n = folder * kFolder; n < (folder + 1) * kFolder; n++) if (alive(n) || (n && n == kept_.recording)) return true;
  return false;
}
bool LibraryImpl::saveAlive(uint32_t sector) {
  if (f_open(&file_, kAliveFile, FA_READ | FA_WRITE | FA_OPEN_ALWAYS) != FR_OK) return false;
  const uint32_t have = uint32_t(f_size(&file_) / kBlock);
  uint8_t block[kBlock];
  for (uint32_t s = std::min(have, sector); s <= sector; s++) {
    if (s < have && s != sector) continue;
    UINT done = 0;
    packAlive(block, alive_.data() + s * kAliveBytes);
    if (f_lseek(&file_, s * kBlock) != FR_OK || f_write(&file_, block, kBlock, &done) != FR_OK || done != kBlock) return false;
  }
  return f_close(&file_) == FR_OK;
}

// A recording that fills the card must still find its place in the list: that is made when it starts.
bool LibraryImpl::reserveBit(uint32_t n) {
  if (n / 8 < alive_.size()) return true;
  alive_.resize((n / kBitsPerSector + 1) * kAliveBytes);
  return saveAlive(n / kBitsPerSector);
}

// ---- Opening ------------------------------------------------------------------------
void LibraryImpl::shut() {
  if (tape_) tape_->settle(), tape_->detach(), tape_ = nullptr;
  disk_.unmount();
  mounted_++, revision_++;
  state_ = CardState::Missing;
  kept_ = savedKept_ = {}, keptSector_[0] = keptSector_[1] = 0;
  alive_.clear(), touched_.clear(), hidden_.clear(), held_.clear();
  count_ = 0, rowsFolder_ = UINT32_MAX, trash_ = false, nextTemp_ = 0;
}
CardState LibraryImpl::open() {
  {
    Lock l(*lock_);
    if (diskMode_) return CardState::Missing;
    shut();
    const CardState s = stage_ ? openLocked() : CardState::Missing;
    if (s == CardState::Missing || s == CardState::Foreign || disk_.gone()) {
      disk_.unmount();
      return state_ = s == CardState::Foreign ? s : CardState::Missing;
    }
    state_ = s;
  }
  emptyTrash();
  return state_;
}
CardState LibraryImpl::openLocked() {
  const Disk::Mount m = disk_.mount();
  if (m == Disk::Mount::None) return CardState::Missing;
  const CardState good = disk_.readOnly() ? CardState::ReadOnly : CardState::Ready;
  if (m == Disk::Mount::Blank || (m == Disk::Mount::Unmarked && !loadKept())) {
    bool readable = true;
    if (looksLikeRecorder(readable)) return CardState::Foreign;
    return readable ? good : CardState::Missing;      // nothing is written before there is something to keep
  }
  state_ = good;                                       // changes below need it
  if (!loadLists()) return CardState::Missing;
  if (good == CardState::ReadOnly) return good;
  if (kept_.erasing && !eraseRest()) return disk_.gone() ? CardState::Missing : good;
  if (kept_.recording) adopt(kept_.recording, nullptr);
  FF_DIR dir;
  FILINFO info;
  trash_ = f_opendir(&dir, kTrashDir) == FR_OK && f_readdir(&dir, &info) == FR_OK && info.fname[0];
  return good;
}
bool LibraryImpl::loadKept() {
  bool good = false;
  for (int i = 0; i < 2; i++) {
    keptSector_[i] = 0;
    uint8_t block[kBlock];
    UINT done = 0;
    Kept k;
    if (f_open(&file_, kStateFiles[i], FA_READ) != FR_OK || f_size(&file_) != kBlock) continue;
    keptSector_[i] = disk_.sectorOf(file_.obj.sclust);
    if (f_read(&file_, block, kBlock, &done) != FR_OK || done != kBlock || !unpackKept(block, k)) {
      keptSector_[i] = 0;                              // to be written again
      continue;
    }
    if (!good || k.highest > kept_.highest) kept_ = k;
    good = true;
  }
  return good;
}
bool LibraryImpl::loadAlive() {
  alive_.clear(), count_ = 0;
  if (f_open(&file_, kAliveFile, FA_READ) != FR_OK) return false;
  const uint32_t sectors = uint32_t(f_size(&file_) / kBlock);
  if (sectors > kMostNumbers / kBitsPerSector + 1 || sectors * kBitsPerSector <= kept_.highest) return false;
  alive_.resize(sectors * kAliveBytes);
  bool good = true;
  for (uint32_t s = 0; s < sectors; s++) {
    uint8_t block[kBlock];
    UINT done = 0;
    if (f_read(&file_, block, kBlock, &done) != FR_OK || done != kBlock || !unpackAlive(block, &alive_[s * kAliveBytes])) good = false;
  }
  for (uint8_t b : alive_) count_ += uint32_t(__builtin_popcount(b));
  return good;
}
bool LibraryImpl::loadLists() {
  const bool kept = loadKept(), bits = loadAlive();
  if (disk_.gone()) return false;
  if (kept && bits && keptSector_[0] && keptSector_[1] && disk_.journaled() && !disk_.changedOutside()) return true;
  // The list is lost, or the card was in a computer: look at the folders (not into the notes).
  const std::vector<uint8_t> oldBits = alive_;
  const Kept old = kept_;
  const bool whole = kept && bits && disk_.journaled() && keptSector_[0] && keptSector_[1];
  if (!rescan(bits)) return false;
  if (disk_.readOnly()) return true;
  if (!whole) disk_.distrustCount();                   // who knows what else is not as we left it
  uint8_t a[kBlock], b[kBlock];
  packKept(a, old), packKept(b, kept_);
  if (whole && alive_ == oldBits && !std::memcmp(a, b, kBlock)) {
    // Nothing of ours has changed. Only remember that this was checked.
    if (disk_.begin() && !(disk_.stamp() && disk_.commit())) disk_.rollback();
    return !disk_.gone();
  }
  if (!disk_.journaled() && !disk_.prepare()) return !disk_.gone();
  return createLists() || !disk_.gone();
}
bool LibraryImpl::rescan(bool trustOld) {
  Kept k = kept_;
  std::fill(std::begin(k.parts), std::end(k.parts), 0);
  k.screenshots = 0;
  // A note that was listed stays listed even if its sound is missing now: the user is told, and can delete it.
  std::vector<uint8_t> bits;
  if (trustOld) bits = alive_;
  FF_DIR outer, inner;
  FILINFO info;
  FRESULT r = f_opendir(&outer, kDataDir);
  if (r == FR_NO_PATH || r == FR_NO_FILE) return true;
  while (r == FR_OK && (r = f_readdir(&outer, &info)) == FR_OK && info.fname[0]) {
    uint32_t folder = 0;
    if (!(info.fattrib & AM_DIR) || !folderName(info.fname, 'N', folder)) continue;
    r = f_opendir(&inner, folderPath(folder));
    while (r == FR_OK && (r = f_readdir(&inner, &info)) == FR_OK && info.fname[0]) {
      uint32_t n = 0;
      Part part;
      if ((info.fattrib & AM_DIR) || !partName(info.fname, n, part) || n / kFolder != folder || n > kMostNumbers) continue;
      if (n == k.recording) continue;
      k.parts[int(part)] += info.fsize;
      k.highest = std::max(k.highest, n);
      if (part != Part::Audio) continue;
      if (n / 8 >= bits.size()) bits.resize((n / kBitsPerSector + 1) * kAliveBytes);
      bits[n / 8] |= uint8_t(1 << (n % 8));
    }
  }
  if (r == FR_OK) r = f_opendir(&outer, kShotsDir);
  while (r == FR_OK && (r = f_readdir(&outer, &info)) == FR_OK && info.fname[0]) {
    uint32_t folder = 0, counter = 0;
    if (!(info.fattrib & AM_DIR) || !folderName(info.fname, 'S', folder)) continue;
    r = f_opendir(&inner, inside(kShotsDir, info.fname));
    while (r == FR_OK && (r = f_readdir(&inner, &info)) == FR_OK && info.fname[0]) {
      if ((info.fattrib & AM_DIR) || !screenshotName(info.fname, counter)) continue;
      k.screenshots += info.fsize, k.screenshot = std::max(k.screenshot, counter);
    }
  }
  if (r != FR_OK && r != FR_NO_PATH && r != FR_NO_FILE) return false;
  alive_ = std::move(bits), kept_ = k, count_ = 0;
  for (uint8_t b : alive_) count_ += uint32_t(__builtin_popcount(b));
  return true;
}
// Writes the counters and the bits as they are in memory, with the files and folders they need.
bool LibraryImpl::createLists() {
  if (!disk_.begin()) return false;
  if (alive_.empty() || alive_.size() < (kept_.highest / kBitsPerSector + 1) * kAliveBytes) {
    alive_.resize((kept_.highest / kBitsPerSector + 1) * kAliveBytes);
  }
  bool ok = true;
  for (const char* folder : {kTrashDir, kShotsDir, kPrivateDir}) {
    const FRESULT r = f_mkdir(folder);
    ok = ok && (r == FR_OK || r == FR_EXIST);
  }
  uint8_t block[kBlock];
  packKept(block, kept_);
  for (int i = 0; ok && i < 2; i++) {
    UINT done = 0;
    ok = f_open(&file_, kStateFiles[i], FA_WRITE | FA_OPEN_ALWAYS) == FR_OK && f_write(&file_, block, kBlock, &done) == FR_OK &&
         done == kBlock && f_truncate(&file_) == FR_OK && f_close(&file_) == FR_OK;
    if (ok) keptSector_[i] = disk_.sectorOf(file_.obj.sclust);
  }
  if (ok) {
    const FRESULT r = f_unlink(kAliveFile);
    ok = r == FR_OK || r == FR_NO_FILE;
  }
  for (uint32_t s = 0; ok && s < alive_.size() / kAliveBytes; s++) ok = saveAlive(s);
  if (ok && disk_.stamp() && disk_.commit()) return true;
  disk_.rollback();
  keptSector_[0] = keptSector_[1] = 0;
  return false;
}
// A recording that a power cut or an error ended: lists it with its real length.
bool LibraryImpl::adopt(uint32_t n, Note* out) {
  Change c(*this);
  if (!c) return false;
  const Path path = partPath(n, Part::Audio);
  FILINFO info;
  const FRESULT r = f_stat(path, &info);
  if (r != FR_OK && r != FR_NO_FILE && r != FR_NO_PATH) return false;
  kept_.recording = 0;
  if (r != FR_OK || info.fsize < kWavHeader + 2) {    // power failed before the first checkpoint
    if (removeFile(path, nullptr)) c.commit();
    return false;
  }
  Note note;
  if (!makeRow(n, note) || !storeRow(n, &note)) return false;
  setAlive(n, true);
  kept_.parts[int(Part::Audio)] += info.fsize;
  if (!c.commit()) return false;
  revision_++;
  if (out) *out = note;
  return true;
}

// ---- Rows ----------------------------------------------------------------------------
bool LibraryImpl::openRows(uint32_t folder, bool create) {
  if (rowsFolder_ == folder) return true;
  rowsFolder_ = UINT32_MAX;
  const bool write = state_ == CardState::Ready;
  if (f_open(&rows_, rowsPath(folder), BYTE(FA_READ | (write ? FA_WRITE : 0) | (create ? FA_OPEN_ALWAYS : 0))) != FR_OK) return false;
  rowsFolder_ = folder;
  return true;
}
bool LibraryImpl::loadRow(uint32_t n, Note& out) {
  const uint32_t from = n % kFolder * kBlock;
  if (!openRows(n / kFolder, false) || f_size(&rows_) < from + kBlock) return false;
  // Seeking into the middle of a sector makes FatFs load exactly that sector into its buffer.
  if (f_lseek(&rows_, from + 1) != FR_OK) { rowsFolder_ = UINT32_MAX; return false; }
  return unpackRow(rows_.buf, n, out);
}
bool LibraryImpl::storeRow(uint32_t n, const Note* note) {
  uint8_t block[kBlock] = {};
  const uint32_t from = n % kFolder * kBlock;
  if (note) packRow(block, *note);
  if (note ? !reserveRow(n) : !openRows(n / kFolder, false) || f_size(&rows_) < from + kBlock) return !note;
  if (f_lseek(&rows_, from + 1) != FR_OK || !disk_.put(rows_.sect, block)) return false;
  std::memcpy(rows_.buf, block, kBlock);
  return true;
}
// A copied-in note can be far behind the last line. The lines between them do not fit into one transaction.
void LibraryImpl::growRows(uint32_t n) {
  constexpr uint32_t kStep = 16;
  uint32_t have = openRows(n / kFolder, false) ? uint32_t(f_size(&rows_)) / kBlock : 0;
  for (const uint32_t want = n % kFolder; have + kStep < want;) {
    Change c(*this);
    have += kStep;
    if (!c || !reserveRow(n / kFolder * kFolder + have - 1) || !c.commit()) return;   // storing the line then says so
  }
}
bool LibraryImpl::reserveRow(uint32_t n) {
  if (!openRows(n / kFolder, true)) return false;
  const uint32_t end = (n % kFolder + 1) * kBlock;
  if (f_size(&rows_) >= end) return true;
  // Zeros up to and with the new line: free space may still hold an old list.
  const uint8_t none[kBlock] = {};
  UINT done = 0;
  if (f_lseek(&rows_, f_size(&rows_) / kBlock * kBlock) != FR_OK) return false;
  while (f_tell(&rows_) < end) if (f_write(&rows_, none, kBlock, &done) != FR_OK || done != kBlock) return false;
  return f_sync(&rows_) == FR_OK;
}
bool LibraryImpl::rowOf(uint32_t n, Note& out, bool& rebuilt) {
  if (loadRow(n, out)) return true;
  if (disk_.gone()) return false;
  rebuilt = true;
  return makeRow(n, out);
}
// Length and waveform from the sound itself. One sector per bar is enough for a picture 48 bars wide.
void LibraryImpl::picture(uint32_t n, Note& out) {
  if (f_open(&file_, partPath(n, Part::Audio), FA_READ) != FR_OK) return;
  const auto wav = audio::parseWav(uint32_t(f_size(&file_)), [this](uint32_t from, void* to, size_t size) {
    UINT done = 0;
    return f_lseek(&file_, from) == FR_OK && f_read(&file_, to, size, &done) == FR_OK && done == size;
  });
  if (!wav) return;
  out.samples = wav->samples;
  float level[model::kWaveBars] = {}, highest = 0;
  for (uint32_t i = 0; i < uint32_t(model::kWaveBars); i++) {
    int16_t samples[kBlock / 2];
    UINT done = 0;
    const uint32_t from = wav->offset + uint32_t(uint64_t(wav->samples) * 2 * i / uint32_t(model::kWaveBars) / kBlock * kBlock);
    if (f_lseek(&file_, from) != FR_OK || f_read(&file_, samples, sizeof samples, &done) != FR_OK || done < 2) return;
    float sum = 0, squares = 0;
    const float count = float(done / 2);
    for (UINT s = 0; s < done / 2; s++) sum += float(samples[s]), squares += float(samples[s]) * float(samples[s]);
    level[i] = std::sqrt(std::max(0.0f, squares / count - sum / count * (sum / count)));
    highest = std::max(highest, level[i]);
  }
  // The same scale as audio::LevelMeter, which pictures a recording while it is captured.
  for (int i = 0; i < model::kWaveBars; i++) out.wave[i] = highest < 1 ? uint8_t(0) : uint8_t(std::lround(15 * std::sqrt(level[i] / highest)));
}
// From the files alone. The title is not known here: whoever reads the insights can set it with update().
bool LibraryImpl::makeRow(uint32_t n, Note& out) {
  out = {};
  out.number = n;
  if (f_open(&file_, partPath(n, Part::Audio), FA_READ) == FR_OK) {
    out.audioBytes = uint32_t(f_size(&file_));
    uint8_t block[kWavHeader];
    UINT done = 0;
    if (f_read(&file_, block, sizeof block, &done) == FR_OK && done == sizeof block) out.created = createdFrom(block);
    picture(n, out);
  }
  if (disk_.gone()) return false;
  FILINFO info;
  out.compact = f_stat(partPath(n, Part::Compact), &info) == FR_OK;
  out.formatted = f_stat(partPath(n, Part::Formatted), &info) == FR_OK;
  out.insights = f_stat(partPath(n, Part::Insights), &info) == FR_OK;
  out.moments = f_stat(partPath(n, Part::Moments), &info) == FR_OK;
  // Only the start of the text: a list line must stay cheap. Whether all of it is good shows when it is read.
  if (f_open(&file_, partPath(n, Part::Text), FA_READ) == FR_OK) {
    uint8_t head[kPartHeader];
    char start[256];
    UINT done = 0;
    uint32_t length = 0, crc = 0;
    if (f_read(&file_, head, sizeof head, &done) == FR_OK && done == sizeof head && unpackPart(head, length, crc) &&
        length == f_size(&file_) - kPartHeader && f_read(&file_, start, sizeof start, &done) == FR_OK) {
      out.text = length ? TextState::Done : TextState::NoSpeech;
      out.preview = cutText({start, done}, 232);
    }
  }
  return !disk_.gone();
}
bool LibraryImpl::list(uint32_t from, uint32_t count, std::vector<Note>& out) {
  Lock l(*lock_);
  out.clear();
  if (!usable()) return false;
  const uint32_t visibleNow = count_ - uint32_t(hidden_.size());
  if (from >= visibleNow || !count) return true;
  count = std::min(count, visibleNow - from);
  out.reserve(count);
  std::vector<size_t> repaired;
  for (uint32_t n = at(from); n && out.size() < count; n--) {
    if (!visible(n)) continue;
    bool rebuilt = false;
    Note note;
    if (!rowOf(n, note, rebuilt)) { lookAfterCard(); out.clear(); return false; }
    if (rebuilt) repaired.push_back(out.size());
    out.push_back(std::move(note));
  }
  if (!repaired.empty() && state_ == CardState::Ready) {
    for (size_t i = 0; i < repaired.size();) {        // lost lines are written back, a few at a time
      growRows(out[repaired[i]].number);
      Change c(*this);
      bool ok = bool(c);
      for (size_t k = 0; ok && k < 8 && i < repaired.size(); k++, i++) ok = storeRow(out[repaired[i]].number, &out[repaired[i]]);
      if (!ok || !c.commit()) break;
    }
  }
  return true;
}
bool LibraryImpl::find(uint32_t number, Note& out, uint32_t* position) {
  Lock l(*lock_);
  if (!usable() || !visible(number)) return false;
  bool rebuilt = false;
  if (!rowOf(number, out, rebuilt)) { lookAfterCard(); return false; }
  if (position) {
    uint32_t p = 0;
    for (uint32_t n = uint32_t(alive_.size() * 8); --n > number;) p += visible(n);
    *position = p;
  }
  return true;
}
bool LibraryImpl::update(const Note& note) {
  Lock l(*lock_);
  if (state_ != CardState::Ready || !alive(note.number)) return false;
  Note now;
  bool rebuilt = false;
  if (!rowOf(note.number, now, rebuilt)) { lookAfterCard(); return false; }
  // What describes the files stays as the files are.
  now.text = note.text, now.attempts = note.attempts, now.retryAt = note.retryAt;
  now.title = note.title, now.category = note.category, now.preview = note.preview, now.formattedCost = note.formattedCost;
  now.language = note.language, now.translation = note.translation;
  std::copy(std::begin(note.wave), std::end(note.wave), now.wave);
  growRows(note.number);
  Change c(*this);
  if (!c || !storeRow(note.number, &now) || !c.commit()) return false;
  revision_++;
  return true;
}
bool LibraryImpl::hide(uint32_t number, bool hidden) {
  Lock l(*lock_);
  if (!usable() || !alive(number)) return false;
  if (isHidden(number) == hidden) return true;
  if (hidden) hidden_.push_back(number);
  else unhide(number);
  revision_++;
  return true;
}

// ---- Recording --------------------------------------------------------------------------
std::unique_ptr<Recording> LibraryImpl::record(int64_t createdUtc) {
  Lock l(*lock_);
  if (state_ != CardState::Ready || tape_ || kept_.erasing || !disk_.atLeast(kStartBytes)) { lookAfterCard(); return nullptr; }
  if (kept_.recording) adopt(kept_.recording, nullptr);  // left by an error that has gone away
  if (kept_.recording) return nullptr;
  for (int attempt = 0; attempt < 100; attempt++) {
    growRows(kept_.highest + 1);
    Change c(*this);
    const uint32_t n = kept_.highest + 1;
    if (!c || n > kMostNumbers) return nullptr;
    auto tape = std::unique_ptr<Tape>(new (std::nothrow) Tape(*this, n, createdUtc));
    if (!tape) return nullptr;
    const FRESULT folder = f_mkdir(folderPath(n / kFolder));
    kept_.highest = n, kept_.recording = n;
    const FRESULT r = f_open(&tape->file, partPath(n, Part::Audio), FA_WRITE | FA_CREATE_NEW);
    if (r == FR_EXIST) {                               // never overwrite; the counter was behind
      kept_.recording = 0;
      if (!c.commit()) return nullptr;
      continue;
    }
    uint8_t head[kWavHeader];
    UINT done = 0;
    makeWavHeader(head, 0, createdUtc);
    if ((folder != FR_OK && folder != FR_EXIST) || r != FR_OK || f_write(&tape->file, head, sizeof head, &done) != FR_OK ||
        done != sizeof head || f_sync(&tape->file) != FR_OK || !reserveRow(n) || !reserveBit(n) || !c.commit()) {
      return nullptr;
    }
    tape->started();
    tape_ = tape.get();
    return tape;
  }
  return nullptr;
}

// ---- Texts and private files --------------------------------------------------------------
LibraryImpl::Load LibraryImpl::loadPart(const char* path, std::string& out, size_t limit) {
  out.clear();
  const FRESULT r = f_open(&file_, path, FA_READ);
  if (r == FR_NO_FILE || r == FR_NO_PATH) return Load::Absent;
  if (r != FR_OK) return Load::Failed;
  uint8_t head[kPartHeader];
  UINT done = 0;
  uint32_t length = 0, crc = 0;
  if (f_read(&file_, head, sizeof head, &done) != FR_OK) return Load::Failed;
  if (done != sizeof head || !unpackPart(head, length, crc) || length != f_size(&file_) - kPartHeader) return Load::Damaged;
  if (length > limit) return Load::TooLong;
  out.resize(length);
  if (f_read(&file_, out.data(), length, &done) != FR_OK) { out.clear(); return Load::Failed; }
  if (done == length && crc32(out.data(), length) == crc) return Load::Ok;
  out.clear();
  return Load::Damaged;
}
void LibraryImpl::partLost(uint32_t n, Part part) {
  // The list says there is a text, but it is absent or damaged. Say so, so that it can be made again.
  Note note;
  bool rebuilt = false;
  if (state_ != CardState::Ready || !rowOf(n, note, rebuilt)) return;
  if (part == Part::Text && note.text == TextState::Done) note.text = TextState::None, note.preview.clear();
  else if (part == Part::Insights && note.insights) note.insights = false;
  else if (part == Part::Formatted && note.formatted) note.formatted = false, note.formattedCost = 0, note.translation = model::Translation::None;
  else return;
  Change c(*this);
  if (c && storeRow(n, &note) && c.commit()) revision_++;
}
bool LibraryImpl::readText(uint32_t number, Part part, std::string& out, size_t limit) {
  Lock l(*lock_);
  out.clear();
  if (!usable() || raw(part) || !alive(number)) return false;
  const Load r = loadPart(partPath(number, part), out, limit);
  if (!lookAfterCard()) return false;
  if (r == Load::Absent || r == Load::Damaged) partLost(number, part);
  return r == Load::Ok;
}
std::unique_ptr<Reader> LibraryImpl::read(uint32_t number, Part part) {
  if (!raw(part)) {
    std::string text;
    if (!readText(number, part, text, 1 << 20)) return nullptr;
    return std::unique_ptr<Reader>(new (std::nothrow) TextReader(std::move(text)));
  }
  std::unique_ptr<FileReader> reader;                  // destroyed after the lock is free
  Lock l(*lock_);
  if (!usable() || !alive(number)) return nullptr;
  FIL file;
  if (f_open(&file, partPath(number, part), FA_READ) != FR_OK) { lookAfterCard(); return nullptr; }
  reader.reset(new (std::nothrow) FileReader(*this, number));
  if (reader) reader->file = file;
  return reader;
}
// A complete new file is written first and then exchanged with the old one together with `also`. A long file is
// written in pieces, so that a recording can go on in between; its unfinished pieces lie in the trash folder.
// Pieces end where a cluster ends: a cluster that is already part of a file is changed through the journal, which
// has no room for much of it.
size_t LibraryImpl::pieceBytes() {
  const uint32_t cluster = disk_.clusterBytes();
  return std::max<size_t>(cluster, std::min<size_t>(kPiece, 16 * cluster));
}
bool LibraryImpl::NewFile::add(std::string_view now) {
  if (!started_) {
    if (f_open(&file_, temp_, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return false;
    started_ = true;
  }
  UINT done = 0;
  return now.empty() || (f_write(&file_, now.data(), UINT(now.size()), &done) == FR_OK && done == now.size());
}
bool LibraryImpl::NewFile::piece(std::string_view a, std::string_view b) {
  Change c(l_);
  if (!c || !add(a) || !add(b) || f_sync(&file_) != FR_OK || !c.commit()) return false;
  l_.trash_ = true;
  return true;
}
bool LibraryImpl::NewFile::finish(std::string_view a, std::string_view b, const char* path, const char* folder, uint64_t* total,
                                  const std::function<bool()>& also) {
  Change c(l_);
  if (!c || !add(a) || !add(b)) return false;
  const uint32_t size = uint32_t(f_size(&file_));
  if (f_close(&file_) != FR_OK) return false;
  if (folder) {
    const FRESULT r = f_mkdir(folder);
    if (r != FR_OK && r != FR_EXIST) return false;
  }
  if (!l_.removeFile(path, total) || f_rename(temp_, path) != FR_OK) return false;
  if (total) *total += size;
  return also() && c.commit();
}
bool LibraryImpl::replaceFile(const char* path, const char* folder, std::string_view head, std::string_view body,
                              uint64_t* total, const std::function<bool()>& also) {
  const uint32_t mounted = mounted_;
  if (!disk_.atLeast(head.size() + body.size() + kReserve)) { lookAfterCard(); return false; }
  auto file = std::unique_ptr<NewFile>(new (std::nothrow) NewFile(*this));
  if (!file) return false;
  for (size_t piece = pieceBytes(); head.size() + body.size() > piece; head = {}) {
    const std::string_view now = body.substr(0, piece - head.size());
    if (!file->piece(head, now)) return false;
    body.remove_prefix(now.size());
    lock_->unlock();                                   // the caller's Lock: held again before we go on
    lock_->lock();
    if (mounted != mounted_) return false;
  }
  return file->finish(head, body, path, folder, total, also);
}

// An MP3 copy, written while it is being made: an hour of it does not fit into memory.
class LibraryImpl::CopyWriter final : public Writer {
 public:
  CopyWriter(LibraryImpl& l, uint32_t number) : l_(l), number_(number), mounted_(l.mounted_), size_(l.pieceBytes()), file_(l) {
    buffer_.reset(new (std::nothrow) char[size_]);
  }
  ~CopyWriter() override {
    {
      Lock l(*l_.lock_);
      file_.close();
    }
    l_.emptyTrash();
  }
  bool ready() const { return buffer_ != nullptr; }
  bool append(const void* data, size_t size) override {
    const char* from = static_cast<const char*>(data);
    while (size && !broken_) {
      const size_t now = std::min(size, size_ - used_);
      std::memcpy(buffer_.get() + used_, from, now);
      used_ += now, from += now, size -= now;
      if (used_ < size_ || !size) continue;            // the last piece belongs to finish()
      flush();
    }
    if (used_ == size_ && !broken_) flush();
    return !broken_;
  }
  bool finish() override {
    if (broken_) return false;
    broken_ = true;
    bool ok = false;
    {
      Lock l(*l_.lock_);
      Note note;
      bool rebuilt = false;
      if (!usable() || !l_.rowOf(number_, note, rebuilt) || note.compact) return false;
      ok = file_.finish({buffer_.get(), used_}, {}, partPath(number_, Part::Compact), nullptr, &l_.kept_.parts[int(Part::Compact)], [&] {
        note.compact = true;
        return l_.storeRow(number_, &note);
      });
      l_.lookAfterCard();
      if (ok) l_.revision_++;
    }
    return ok;
  }

 private:
  bool usable() { return mounted_ == l_.mounted_ && l_.state_ == CardState::Ready && l_.alive(number_); }
  void flush() {
    Lock l(*l_.lock_);
    broken_ = !usable() || !l_.disk_.atLeast(size_ + kReserve) || !file_.piece({buffer_.get(), used_}, {});
    used_ = 0;
    if (broken_) l_.lookAfterCard();
  }
  LibraryImpl& l_;
  const uint32_t number_, mounted_;
  const size_t size_;
  size_t used_ = 0;
  bool broken_ = false;
  std::unique_ptr<char[]> buffer_;
  NewFile file_;
};
std::unique_ptr<Writer> LibraryImpl::writeCompact(uint32_t number) {
  std::unique_ptr<CopyWriter> w;                       // destroyed after the lock is free
  Lock l(*lock_);
  if (state_ != CardState::Ready || !alive(number)) return nullptr;
  w.reset(new (std::nothrow) CopyWriter(*this, number));
  if (!w || !w->ready()) return nullptr;
  return w;
}
bool LibraryImpl::writeText(uint32_t number, Part part, std::string_view text) {
  bool ok = false;
  {
    Lock l(*lock_);
    if (state_ != CardState::Ready || part == Part::Audio || !alive(number)) return false;
    if (part == Part::Compact && held(number)) return false;   // someone is reading the old one
    uint8_t head[kPartHeader];
    packPart(head, text);
    const std::string_view start(reinterpret_cast<const char*>(head), raw(part) ? 0 : sizeof head);
    ok = replaceFile(partPath(number, part), nullptr, start, text, &kept_.parts[int(part)], [&] {
      if (!alive(number)) return false;                // deleted while a long text was written
      if (part == Part::Moments) return true;
      Note note;
      bool rebuilt = false;
      if (!rowOf(number, note, rebuilt)) return false;
      if (part == Part::Text) {
        note.text = text.empty() ? TextState::NoSpeech : TextState::Done;
        note.attempts = 0, note.retryAt = 0, note.preview = cutText(text, 232);
      }
      note.compact |= part == Part::Compact, note.formatted |= part == Part::Formatted, note.insights |= part == Part::Insights;
      return storeRow(number, &note);
    });
    lookAfterCard();
    if (ok) revision_++;
  }
  emptyTrash();
  return ok;
}
bool LibraryImpl::loadBlob(const char* name, std::string& out, size_t limit) {
  Lock l(*lock_);
  out.clear();
  if (!usable() || !privateName(name)) return false;
  const Load r = loadPart(inside(kPrivateDir, name), out, limit);
  return lookAfterCard() && r == Load::Ok;
}
bool LibraryImpl::saveBlob(const char* name, std::string_view data) {
  bool ok = false;
  {
    Lock l(*lock_);
    if (state_ != CardState::Ready || !privateName(name)) return false;
    uint8_t head[kPartHeader];
    packPart(head, data);
    ok = replaceFile(inside(kPrivateDir, name), nullptr, {reinterpret_cast<const char*>(head), sizeof head}, data, nullptr, [] { return true; });
    lookAfterCard();
  }
  emptyTrash();
  return ok;
}

// ---- Screenshots ------------------------------------------------------------------------
namespace {
Path shotFolder(uint32_t counter) {
  Path p;
  std::snprintf(p.text, sizeof p.text, "%s/S%05u", kShotsDir, unsigned(counter / 100 % 100'000));
  return p;
}
}  // namespace
std::vector<Screenshot> LibraryImpl::screenshots() {
  Lock l(*lock_);
  std::vector<Screenshot> out;
  if (!usable() || !disk_.journaled()) return out;
  FF_DIR outer, inner;
  FILINFO info;
  FRESULT r = f_opendir(&outer, kShotsDir);
  while (r == FR_OK && (r = f_readdir(&outer, &info)) == FR_OK && info.fname[0]) {
    uint32_t folder = 0, counter = 0;
    if (!(info.fattrib & AM_DIR) || !folderName(info.fname, 'S', folder)) continue;
    r = f_opendir(&inner, inside(kShotsDir, info.fname));
    while (r == FR_OK && (r = f_readdir(&inner, &info)) == FR_OK && info.fname[0]) {
      if (!(info.fattrib & AM_DIR) && screenshotName(info.fname, counter)) out.push_back({info.fname, uint32_t(info.fsize)});
    }
  }
  lookAfterCard();
  return out;
}
std::unique_ptr<Reader> LibraryImpl::readScreenshot(const std::string& name) {
  uint32_t counter = 0;
  if (!screenshotName(name, counter)) return nullptr;
  std::unique_ptr<FileReader> reader;
  Lock l(*lock_);
  FIL file;
  if (!usable() || f_open(&file, inside(shotFolder(counter), name.c_str()), FA_READ) != FR_OK) { lookAfterCard(); return nullptr; }
  reader.reset(new (std::nothrow) FileReader(*this, 0));
  if (reader) reader->file = file;
  return reader;
}
bool LibraryImpl::saveScreenshot(const std::string& name, const uint8_t* data, size_t size) {
  uint32_t counter = 0;
  if (!screenshotName(name, counter)) return false;
  bool ok = false;
  {
    Lock l(*lock_);
    if (state_ != CardState::Ready || held(0)) return false;
    const Path folder = shotFolder(counter);
    ok = replaceFile(inside(folder, name.c_str()), folder, {}, {reinterpret_cast<const char*>(data), size}, &kept_.screenshots, [&] {
      kept_.screenshot = std::max(kept_.screenshot, counter);
      return true;
    });
    lookAfterCard();
  }
  emptyTrash();
  return ok;
}
uint32_t LibraryImpl::nextScreenshot() {
  Lock l(*lock_);
  Change c(*this);
  if (!c) return 0;
  const uint32_t n = ++kept_.screenshot;
  return c.commit() ? n : 0;
}

// ---- Removing -----------------------------------------------------------------------------
// In a transaction. A long file is only moved to the trash here; its space is freed in later steps.
bool LibraryImpl::removeFile(const char* path, uint64_t* total) {
  FRESULT r = f_open(&file_, path, FA_READ);
  if (r == FR_NO_FILE || r == FR_NO_PATH) return true;
  uint32_t rest = 0;
  if (r != FR_OK || (file_.obj.attr & AM_RDO) || !disk_.shortenTo(file_.obj.sclust, kFreeRuns, rest)) return false;
  const uint64_t size = f_size(&file_);
  if (rest) r = f_rename(path, trashPath('X', nextTemp_++)), trash_ = true;
  else r = f_unlink(path);
  if (total) *total -= std::min(*total, size);
  return r == FR_OK;
}
bool LibraryImpl::dropNote(uint32_t n) {
  for (int p = 0; p < 6; p++) if (!removeFile(partPath(n, Part(p)), &kept_.parts[p])) return false;
  setAlive(n, false);
  if (folderInUse(n / kFolder)) return storeRow(n, nullptr);
  rowsFolder_ = UINT32_MAX;
  if (!removeFile(rowsPath(n / kFolder), nullptr)) return false;
  const FRESULT r = f_unlink(folderPath(n / kFolder));   // stays if it holds something else
  return r == FR_OK || r == FR_DENIED;
}
bool LibraryImpl::trashStep() {
  if (!trash_) return false;
  trash_ = false;                                      // on any error: again at the next start
  Change c(*this);
  FF_DIR dir;
  FILINFO info;
  if (!c || f_opendir(&dir, kTrashDir) != FR_OK) return false;
  bool more = false;
  while (!more && f_readdir(&dir, &info) == FR_OK && info.fname[0]) {
    const Path path = inside(kTrashDir, info.fname);
    uint32_t rest = 0;
    if ((info.fattrib & AM_DIR) || !trashName(info.fname) || (writers_ && info.fname[0] == 'W') || f_open(&file_, path, FA_READ | FA_WRITE) != FR_OK) continue;
    if (!disk_.shortenTo(file_.obj.sclust, kFreeRuns, rest)) return false;
    if (rest) {
      if (f_lseek(&file_, rest) != FR_OK || f_truncate(&file_) != FR_OK || f_sync(&file_) != FR_OK) return false;
      more = true;
    } else if (f_unlink(path) != FR_OK) {
      return false;
    }
    more = more || disk_.used() > kEnough;
  }
  if (!c.commit()) return false;
  return trash_ = more;
}
void LibraryImpl::emptyTrash() {
  for (bool more = true; more;) {
    { Lock l(*lock_); more = trashStep(); }
    if (more) tasks_.sleep(1);
  }
}
Removal LibraryImpl::remove(uint32_t number, const int64_t* createdUtc) {
  {
    Lock l(*lock_);
    if (!usable()) return Removal::Failed;
    if (tape_ && tape_->number() == number) return Removal::Busy;
    if (!alive(number)) return Removal::NotFound;
    if (createdUtc) {
      Note note;
      bool rebuilt = false;
      if (!rowOf(number, note, rebuilt)) { lookAfterCard(); return Removal::Failed; }
      if (note.created != *createdUtc) return Removal::Changed;
    }
    if (held(number)) return Removal::Busy;
    Change c(*this);
    if (!c || !dropNote(number) || !c.commit()) return Removal::Failed;
    unhide(number);
    revision_++;
  }
  emptyTrash();
  return Removal::Done;
}
Removal LibraryImpl::removeAll(uint32_t last) {
  uint32_t most = kFolder;                             // notes in one transaction
  for (;;) {
    {
      Lock l(*lock_);
      if (state_ != CardState::Ready) return Removal::Failed;
      if (tape_ || std::any_of(held_.begin(), held_.end(), [](const Held& h) { return h.number != 0; })) return Removal::Busy;
      uint32_t from = uint32_t(std::min<uint64_t>(alive_.size() * 8, uint64_t(last) + 1));
      while (from > 1 && !alive(from - 1)) from--;
      if (from <= 1) break;
      Change c(*this);
      bool ok = bool(c);
      uint32_t done = 0;
      for (uint32_t n = from; ok && --n && done < most && disk_.used() <= kEnough;) {
        if (alive(n)) ok = dropNote(n), done++;
      }
      if (ok && c.commit()) {
        std::erase_if(hidden_, [this](uint32_t n) { return !alive(n); });
        revision_++;
      } else if (done > 1 && !disk_.gone()) {
        most = 1;                                      // too much at once on a fragmented card, or one bad note
      } else {
        return Removal::Failed;
      }
    }
    emptyTrash();
    tasks_.sleep(2);                           // a recording that begins now must not wait for hundreds of notes
  }
  emptyTrash();
  return Removal::Done;
}

// Removes what this firmware made from one folder, a few files per transaction. Anything else stays, and so
// does a folder that holds it. Kinds: 0 DATA, 1 a folder of notes, 2 SHOTS, 3 a folder of screenshots,
// 4 PRIVATE, 5 TRASH.
LibraryImpl::Step LibraryImpl::eraseIn(const char* folder, int kind) {
  FF_DIR dir;
  FILINFO info;
  FRESULT r = f_opendir(&dir, folder);
  if (r == FR_NO_PATH || r == FR_NO_FILE) return Step::Done;
  while (r == FR_OK && (r = f_readdir(&dir, &info)) == FR_OK && info.fname[0]) {
    uint32_t number = 0;
    Part part;
    const Path path = inside(folder, info.fname);
    if (info.fattrib & AM_DIR) {
      int inner = 0;
      if (kind == 0) {
        inner = folderName(info.fname, 'N', number) ? 1 : !std::strcmp(info.fname, "SHOTS") ? 2 :
                !std::strcmp(info.fname, "PRIVATE") ? 4 : !std::strcmp(info.fname, "TRASH") ? 5 : 0;
      } else if (kind == 2 && folderName(info.fname, 'S', number)) {
        inner = 3;
      }
      if (!inner) continue;
      const Step s = eraseIn(path, inner);
      if (s != Step::Done) return s;
      const FRESULT gone = f_unlink(path);
      if (gone != FR_OK && gone != FR_DENIED) return Step::Failed;
    } else {
      bool mine = kind == 1 ? partName(info.fname, number, part) || !std::strcmp(info.fname, "ROWS.DAT")
                : kind == 3 ? screenshotName(info.fname, number) : false;
      if (kind == 4 || kind == 5) {
        mine = kind == 5 && trashName(info.fname);
        uint8_t head[kPartHeader];
        UINT done = 0;
        uint32_t length = 0, crc = 0;
        if (kind == 4 && f_open(&file_, path, FA_READ) == FR_OK && f_read(&file_, head, sizeof head, &done) == FR_OK) {
          mine = done == sizeof head && unpackPart(head, length, crc);
        }
        // Perhaps ours and damaged, perhaps someone else's: leave it, but do not claim that all is gone.
        if (kind == 4 && !mine && privateName(info.fname)) unsure_ = true;
      }
      if (!mine) continue;
      uint32_t rest = 0;
      if (f_open(&file_, path, FA_READ | FA_WRITE) != FR_OK || !disk_.shortenTo(file_.obj.sclust, kFreeRuns, rest)) return Step::Failed;
      if (rest) {
        if (f_lseek(&file_, rest) != FR_OK || f_truncate(&file_) != FR_OK || f_sync(&file_) != FR_OK) return Step::Failed;
        return Step::More;
      }
      if (f_unlink(path) != FR_OK) return Step::Failed;
    }
    if (disk_.used() > kEnough) return Step::More;
  }
  return r == FR_OK ? Step::Done : Step::Failed;
}
bool LibraryImpl::eraseRest() {
  rowsFolder_ = UINT32_MAX;
  Step s = Step::More;
  unsure_ = false;
  while (s == Step::More) {
    Change c(*this);
    s = c ? eraseIn(kDataDir, 0) : Step::Failed;
    if (s != Step::Failed && !c.commit()) s = Step::Failed;
  }
  bool ok = s == Step::Done && disk_.begin();
  if (ok) {
    const auto gone = [](const char* path) {
      const FRESULT r = f_unlink(path);
      return r == FR_OK || r == FR_NO_FILE || r == FR_NO_PATH;
    };
    ok = gone(kAliveFile) && gone(kStateFiles[0]) && gone(kStateFiles[1]);
    f_unlink(kDataDir);                                // these two stay if someone else's file is in them
    ok = ok && gone("/RECORDER/CARD.DAT");
    f_unlink("/RECORDER");
    if (ok) ok = disk_.commitRemoval();
    else disk_.rollback();
  }
  revision_++;
  if (ok) {
    kept_ = {}, keptSector_[0] = keptSector_[1] = 0;
    alive_.clear(), hidden_.clear(), count_ = 0, trash_ = false;
    return !unsure_;
  }
  if (!lookAfterCard()) return false;                  // the next start goes on
  // Something resists. Show what is left, and do not erase what is recorded from now on.
  hidden_.clear();
  rescan(false);
  kept_.erasing = 0;
  createLists();                                       // if this fails too, begin() tries it again before any change
  return false;
}
bool LibraryImpl::eraseEverything() {
  Lock l(*lock_);
  if (state_ != CardState::Ready || tape_ || !held_.empty()) return false;
  if (!disk_.journaled()) return true;                 // never written
  {
    Change c(*this);
    if (!c) return false;
    kept_.erasing = 1;
    if (!c.commit()) return false;
  }
  return eraseRest();
}

// ---- Space ----------------------------------------------------------------------------------
bool LibraryImpl::tidy() {
  Lock l(*lock_);
  if (!usable()) return false;
  if (trash_) return trashStep() || !disk_.freeCertain();
  if (tape_) return false;
  if (kept_.recording && adopt(kept_.recording, nullptr)) return true;   // left by an error that has gone away
  if (disk_.freeCertain()) {                           // nothing to do but to see whether the card is still there
    disk_.probe();
    lookAfterCard();
    return false;
  }
  const bool done = disk_.countStep(stage_, kStage / kBlock);
  lookAfterCard();
  return !done;
}
bool LibraryImpl::usage(Usage& out) {
  Lock l(*lock_);
  out = {};
  if (!usable()) return false;
  out.total = disk_.totalBytes(), out.free = std::min(disk_.freeBytes(), out.total);
  std::copy(std::begin(kept_.parts), std::end(kept_.parts), out.parts);
  out.recordings = kept_.parts[0], out.screenshots = kept_.screenshots;
  for (int p = 1; p < 6; p++) out.generated += kept_.parts[p];
  const uint64_t known = out.free + out.recordings + out.generated + out.screenshots;
  out.other = out.total - std::min(out.total, known);
  return true;
}

}  // namespace

std::unique_ptr<Library> makeLibrary(platform::Board& board) { return std::make_unique<LibraryImpl>(board); }

}  // namespace services
