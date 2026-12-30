#include "services/library_disk.h"

#include <algorithm>
#include <cstring>
#include <ctime>

extern "C" {
#include "third_party/fatfs/diskio.h"
}

namespace services {
namespace {

Disk* active = nullptr;                   // FatFs knows drives only by number; there is one card

constexpr uint32_t kFileSectors = 2 + Disk::kRoom;    // marker, journal header, journal
constexpr uint32_t kJournal = 0x314E524A;             // JRN1
constexpr char kMarker[] = "Ideas Recorder card, layout 1. Notes are in DATA. Please do not change this folder.\r\n";
constexpr char kFolderName[12] = "RECORDER   ", kMarkerName[12] = "CARD    DAT";
constexpr char kFolder[] = "/RECORDER", kMarkerFile[] = "/RECORDER/CARD.DAT", kData[] = "/RECORDER/DATA";
// FSInfo has 480 reserved bytes. The last eight of them tell whether the free count is still the one
// this firmware wrote, and whether it was counted or only taken over from whoever formatted the card.
constexpr size_t kStamp = 476;
constexpr uint32_t kCounted = 0x544E5543, kTakenOver = 0x59504F43;

void makeMarker(uint8_t (&out)[kBlock]) {
  std::memset(out, 0, sizeof out);
  std::memcpy(out, kMarker, sizeof kMarker - 1);
  put32(out + kBlock - 8, kFileSectors);
  put32(out + kBlock - 4, crc32(out, kBlock - 4));
}
// Checks the journal and compares sectors. It must not be a CRC-32: our records end with a CRC-32 of their own,
// and a CRC over data and its CRC is the same for all contents. (Found by the power cuts: a journal half new
// and half old passed.) This is FNV-1a over words, 64 bits wide, with the high half folded in.
uint32_t mixed(const uint8_t* data, size_t size, uint32_t seed = 0) {
  uint64_t h = 0xCBF29CE484222325u ^ seed;
  for (size_t i = 0; i + 4 <= size; i += 4) h = (h ^ get32(data + i)) * 0x100000001B3u, h ^= h >> 32;
  return uint32_t(h ^ h >> 32);
}
uint32_t stampOf(const uint8_t* info) { return crc32(info + 484, 12, crc32(info + kStamp, 4)); }

}  // namespace

Disk::Disk(platform::Board& board) : board_(board), card_(board.card()) {
  buffer_ = static_cast<uint8_t*>(board.allocate(kBlock * (1 + kRoom)));
}
Disk::~Disk() {
  unmount();
  if (active == this) active = nullptr;
}

// ---- The bytes on the card ------------------------------------------------------
bool Disk::rawRead(uint32_t sector, uint8_t* data, uint32_t count) {
  if (gone_) return false;
  // One repeat: a single failed transfer is common on a bad contact. After that, one other sector tells
  // a damaged place from a card that is gone.
  if (!card_.read(sector, data, count) && !card_.read(sector, data, count)) {
    uint8_t probe[kBlock];
    if (!card_.read(fs_.volbase, probe, 1)) gone_ = true;
    return false;
  }
  if (count == 1) seen_[sector % 64] = {sector, mixed(data, kBlock)};
  return true;
}
bool Disk::rawWrite(uint32_t sector, const uint8_t* data, uint32_t count) {
  if (gone_ || info_.readOnly) return false;
  for (uint32_t i = 0; i < count; i++) {
    Seen& s = seen_[(sector + i) % 64];
    if (s.sector == sector + i) s = {};
  }
  if (fatSector_ >= sector && fatSector_ - sector < count) fatSector_ = 0;
  if (card_.write(sector, data, count) || card_.write(sector, data, count)) return true;
  uint8_t probe[kBlock];
  if (!card_.read(fs_.volbase, probe, 1)) gone_ = true;
  return false;
}
uint32_t Disk::oldChecksum(uint32_t sector, bool& ok) {
  if (seen_[sector % 64].sector == sector) return seen_[sector % 64].sum;
  uint8_t data[kBlock];
  if (!rawRead(sector, data, 1)) { ok = false; return 0; }
  return seen_[sector % 64].sum;
}

// ---- What FatFs sees ----------------------------------------------------------
int Disk::find(uint32_t sector) const {
  for (uint32_t i = 0; i < count_; i++) if (entries_[i].sector == sector) return int(i);
  return -1;
}
bool Disk::read(uint32_t sector, uint8_t* data, uint32_t count) {
  if (count == 1) {
    if (const int i = find(sector); i >= 0) { std::memcpy(data, payload(uint32_t(i)), kBlock); return true; }
    return rawRead(sector, data, 1);
  }
  if (!rawRead(sector, data, count)) return false;
  for (uint32_t i = 0; i < count_; i++) {
    const uint32_t at = entries_[i].sector - sector;
    if (at < count) std::memcpy(data + at * kBlock, payload(i), kBlock);
  }
  return true;
}
bool Disk::keep(uint32_t sector, const uint8_t* data) {
  int i = find(sector);
  if (i < 0) {
    if (stuck_ || count_ == kRoom || !buffer_) { failed_ = true; return false; }
    i = int(count_++);
    entries_[i].sector = sector;
  }
  std::memcpy(payload(uint32_t(i)), data, kBlock);
  return true;
}
bool Disk::isFree(uint32_t sector) {
  const uint32_t cluster = (sector - fs_.database) / fs_.csize + 2;
  const uint32_t at = fs_.fatbase + cluster / 128;
  if (fatSector_ != at) {
    fatSector_ = 0;
    if (!rawRead(at, fat_, 1)) return false;
    fatSector_ = at;
  }
  return (get32(fat_ + cluster % 128 * 4) & 0x0FFFFFFF) == 0;
}
bool Disk::write(uint32_t sector, const uint8_t* data, uint32_t count) {
  if (info_.readOnly || stuck_) { failed_ = true; return false; }
  if (sector >= fs_.database) {
    // FatFs never crosses a cluster in one call, so one look at the FAT is enough.
    if ((growing_ && data != fs_.win) || isFree(sector)) {
      if (rawWrite(sector, data, count)) return true;
      // FatFs reports a failed write of sound, and what came before it is still good. In all other cases it
      // may ignore the error, so remember it for commit().
      if (!growing_) failed_ = true;
      return false;
    }
  } else if (sector >= fs_.fatbase + fs_.fsize) {
    return true;                          // the second FAT is written together with the first, in applyOne()
  } else if (sector == fs_.volbase + 1) {
    uint8_t info[kBlock];
    std::memcpy(info, data, kBlock);
    put32(info + kStamp, freeCertain_ ? kCounted : kTakenOver);
    put32(info + kStamp + 4, stampOf(info));
    return keep(sector, info);
  }
  for (uint32_t i = 0; i < count; i++) if (!keep(sector + i, data + i * kBlock)) return false;
  return true;
}
bool Disk::put(uint32_t sector, const uint8_t (&data)[kBlock]) { return write(sector, data, 1); }

uint32_t Disk::fatTime() {
  int64_t now = 0;
  if (!board_.clock().utc(now) || now < 1735689600) now = 1735689600;   // 2025-01-01: FAT has no "unknown"
  const time_t t = time_t(now);
  tm v{};
  gmtime_r(&t, &v);
  return uint32_t(v.tm_year - 80) << 25 | uint32_t(v.tm_mon + 1) << 21 | uint32_t(v.tm_mday) << 16 |
         uint32_t(v.tm_hour) << 11 | uint32_t(v.tm_min) << 5 | uint32_t(v.tm_sec / 2);
}

// ---- Transactions ------------------------------------------------------------------
bool Disk::flushWindow() {
  if (!fs_.wflag) return true;
  fs_.wflag = 0;
  return write(fs_.winsect, fs_.win, 1);
}
bool Disk::begin() {
  if (!open_ || gone_ || info_.readOnly || !journal_) return false;
  if (stuck_) {                           // the last transaction is safe in the journal: complete it first
    if (!apply(0, 0, true)) return false;
    stuck_ = false, count_ = 0;
  }
  savedFree_ = fs_.free_clst, savedLast_ = fs_.last_clst;
  failed_ = false;
  return true;
}
void Disk::rollback() {
  if (stuck_) return;                     // these sectors are committed
  count_ = 0, failed_ = false, growing_ = false;
  fs_.wflag = 0, fs_.winsect = 0xFFFFFFFF, fs_.fsi_flag &= 0x80;
  fs_.free_clst = savedFree_, fs_.last_clst = savedLast_;
}
bool Disk::applyOne(uint32_t i) {
  // Neighbours go out in one call. Folder and list sectors often are neighbours, the FAT always.
  uint32_t n = 1;
  const uint32_t at = entries_[i].sector, fatEnd = fs_.fatbase + fs_.fsize;
  while (i + n < count_ && entries_[i + n].sector == at + n && at + n != fatEnd) n++;
  if (!rawWrite(at, payload(i), n)) return false;
  const bool fat = at >= fs_.fatbase && at < fatEnd;
  return !fat || fs_.n_fats < 2 || rawWrite(at + fs_.fsize, payload(i), n);
}
bool Disk::apply(uint32_t first, uint32_t last, bool clear) {
  if (first || last) {                    // creating or removing the journal: one sector at a time, in order
    const uint32_t all = count_;
    uint32_t order[kRoom], n = 0;
    for (uint32_t i = 0; i < all; i++) if (entries_[i].sector == first) order[n++] = i;
    for (uint32_t i = 0; i < all; i++) if (entries_[i].sector != first && entries_[i].sector != last) order[n++] = i;
    for (uint32_t i = 0; i < all; i++) if (last != first && entries_[i].sector == last) order[n++] = i;
    for (uint32_t k = 0; k < n; k++) {
      count_ = order[k] + 1;              // keeps applyOne() from joining neighbours
      const bool ok = applyOne(order[k]);
      count_ = all;
      if (!ok) return false;
    }
  } else {
    for (uint32_t i = 0; i < count_;) {
      if (!applyOne(i)) return false;
      const uint32_t at = entries_[i].sector;
      uint32_t n = 1;
      while (i + n < count_ && entries_[i + n].sector == at + n && at + n != fs_.fatbase + fs_.fsize) n++;
      i += n;
    }
  }
  if (!card_.flush()) return false;
  return !clear || clearJournal();
}
bool Disk::clearJournal() {
  const uint8_t none[kBlock] = {};
  return rawWrite(journal_, none, 1) && card_.flush();
}
bool Disk::finish(uint32_t first, uint32_t last, bool clear) {
  if (!flushWindow() || failed_ || stuck_) { rollback(); return false; }
  if (!count_) return true;
  std::memset(buffer_, 0, kBlock);
  put32(buffer_, kJournal), put32(buffer_ + 4, count_), put32(buffer_ + 8, mixed(payload(0), count_ * kBlock));
  bool ok = true;
  for (uint32_t i = 0; i < count_; i++) {
    put32(buffer_ + 16 + 8 * i, entries_[i].sector);
    put32(buffer_ + 20 + 8 * i, oldChecksum(entries_[i].sector, ok));
  }
  put32(buffer_ + kBlock - 4, crc32(buffer_, kBlock - 4));
  // New file contents first, then the journal: it must never point to something that is not there.
  ok = ok && card_.flush();
  if (!ok || !rawWrite(journal_, buffer_, 1 + count_) || !card_.flush()) {
    if (ok && !gone_) clearJournal();     // it may be complete all the same, and we are about to say "failed"
    rollback();
    return false;
  }
  changes_++;                             // from here on the transaction is done, whatever happens
  if (apply(first, last, clear)) count_ = 0;
  else stuck_ = true;
  return true;
}
bool Disk::commit() { return finish(0, 0, true); }

bool Disk::replay() {
  uint8_t head[kBlock], now[kBlock];
  if (!rawRead(journal_, head, 1)) return !gone_;
  const uint32_t n = get32(head + 4);
  if (get32(head) != kJournal || get32(head + kBlock - 4) != crc32(head, kBlock - 4) || !n || n > kRoom) return true;
  if (!rawRead(journal_ + 1, payload(0), n)) return false;
  if (get32(head + 8) != mixed(payload(0), n * kBlock)) return true;       // cut while the journal was written
  // The card may have been in a computer since. Every sector must be as before or as after the transaction,
  // except one that was being written when power failed. Otherwise the journal is outdated: leave the card alone.
  uint32_t strange = 0;
  for (uint32_t i = 0; i < n; i++) {
    entries_[i].sector = get32(head + 16 + 8 * i);
    if (!rawRead(entries_[i].sector, now, 1)) return false;
    const uint32_t sum = mixed(now, kBlock);
    strange += sum != get32(head + 20 + 8 * i) && sum != mixed(payload(i), kBlock);
  }
  if (strange > 1) return info_.readOnly || clearJournal();
  count_ = n;
  if (info_.readOnly) return true;        // read through the memory copy
  if (!apply(0, 0, true)) return false;
  count_ = 0;
  return true;
}

// ---- Mounting ---------------------------------------------------------------------
uint32_t Disk::next(uint32_t cluster) {
  // Used to find the journal, when a FAT sector may be half written. The two copies are never written at once.
  uint8_t data[kBlock];
  for (uint32_t copy = 0; copy < fs_.n_fats; copy++) {
    const uint32_t at = fs_.fatbase + copy * fs_.fsize + cluster / 128;
    if (!(copy ? rawRead(at, data, 1) : read(at, data, 1))) continue;
    const uint32_t v = get32(data + cluster % 128 * 4) & 0x0FFFFFFF;
    if (v >= 2 && v < fs_.n_fatent) return v;
    if (v >= 0x0FFFFFF8) return 0;
  }
  return 0;
}
bool Disk::findEntry(uint32_t folder, const char (&name)[12], Found& out, uint32_t* lastCluster) {
  uint8_t data[kBlock];
  bool found = false, end = false;
  for (uint32_t c = folder, guard = 0; c >= 2 && c < fs_.n_fatent && guard < 2048; c = next(c), guard++) {
    if (lastCluster) *lastCluster = c;
    for (uint32_t s = 0; s < fs_.csize && !found && !end; s++) {
      if (!read(sectorOf(c) + s, data, 1)) return false;
      for (size_t e = 0; e < kBlock && !found && !end; e += 32) {
        if (!data[e]) end = true;
        else if (!std::memcmp(data + e, name, 11) && !(data[e + 11] & 0x08)) {
          out = {sectorOf(c) + s, get16(data + e + 20) << 16 | get16(data + e + 26), data[e + 11]};
          found = true;
        }
      }
    }
    if ((found || end) && !lastCluster) break;
  }
  return found;
}
bool Disk::sound() {
  uint8_t data[kBlock];
  if (!rawRead(fs_.fatbase, data, 1) || data[0] < 0xF0) return false;
  if (fs_.dirbase < 2 || fs_.dirbase >= fs_.n_fatent) return false;
  if (!rawRead(fs_.fatbase + fs_.dirbase / 128, data, 1)) return false;
  const uint32_t root = get32(data + fs_.dirbase % 128 * 4) & 0x0FFFFFFF;
  return (root >= 2 && root < fs_.n_fatent) || root >= 0x0FFFFFF8;
}
Disk::Mount Disk::mount() {
  unmount();
  gone_ = failed_ = stuck_ = growing_ = changedOutside_ = freeCertain_ = false;
  count_ = 0, journal_ = 0, fatSector_ = 0, changes_ = 0, countAt_ = 0, scanFrom_ = UINT32_MAX, scanFound_ = 0;
  for (Seen& s : seen_) s = {};
  info_ = {};
  fs_ = {};
  if (!buffer_ || !card_.open(info_)) return Mount::None;
  open_ = true, active = this;
  if (f_mount(&fs_, "", 1) != FR_OK || fs_.fs_type != FS_FAT32 || !sound()) { unmount(); return Mount::None; }

  Found folder, marker;
  if (!findEntry(fs_.dirbase, kFolderName, folder)) {
    if (!gone_) return Mount::Blank;
    unmount();
    return Mount::None;
  }
  if (!(folder.attributes & AM_DIR)) return Mount::Unmarked;
  if (!findEntry(folder.cluster, kMarkerName, marker)) return gone_ ? Mount::None : Mount::Unmarked;
  uint8_t data[kBlock], want[kBlock];
  makeMarker(want);
  if (marker.cluster < 2 || marker.cluster >= fs_.n_fatent) return Mount::Unmarked;
  if (!rawRead(sectorOf(marker.cluster), data, 1) || std::memcmp(data, want, kBlock)) return gone_ ? Mount::None : Mount::Unmarked;
  journal_ = sectorOf(marker.cluster) + 1;
  if (!replay()) { unmount(); return Mount::None; }
  // Read everything again: the first look may have been at an unfinished state.
  if (f_mount(&fs_, "", 1) != FR_OK || !sound()) { unmount(); return Mount::None; }
  if (!read(fs_.volbase + 1, data, 1)) { unmount(); return Mount::None; }
  const uint32_t kind = get32(data + kStamp);
  const bool ours = (kind == kCounted || kind == kTakenOver) && get32(data + kStamp + 4) == stampOf(data);
  changedOutside_ = !ours, freeCertain_ = ours && kind == kCounted;
  return Mount::Ours;
}
void Disk::unmount() {
  if (!open_) return;
  if (active == this) f_mount(nullptr, "", 0);
  card_.close();
  open_ = false, count_ = 0, stuck_ = false, journal_ = 0;
}

bool Disk::prepare() {
  if (!open_ || gone_ || info_.readOnly || journal_) return false;
  if (fs_.free_clst > fs_.n_fatent - 2 && !countAll()) return false;
  savedFree_ = fs_.free_clst, savedLast_ = fs_.last_clst;
  failed_ = false;
  // Everything new goes into free clusters. The journal in the new file already holds the changes of the
  // FAT, so the one sector that makes the new folder visible is the point of no return, and a cut after it
  // is completed like any other transaction.
  Found folder, file;
  uint32_t parent = fs_.dirbase, last = 0;
  if (findEntry(parent, kFolderName, folder, &last)) {
    parent = folder.cluster;
    findEntry(parent, kMarkerName, file, &last);
  }
  FIL f;
  std::memset(&f, 0, sizeof f);
  FRESULT r = f_mkdir(kFolder);
  if (r == FR_EXIST) r = FR_OK;
  if (r == FR_OK && (r = f_unlink(kMarkerFile)) == FR_NO_FILE) r = FR_OK;
  if (r == FR_OK) r = f_open(&f, kMarkerFile, FA_WRITE | FA_CREATE_NEW);
  if (r == FR_OK) r = f_expand(&f, kFileSectors * kBlock, 1);
  if (r == FR_OK) {
    uint8_t marker[kBlock];
    makeMarker(marker);
    UINT done = 0;
    r = f_write(&f, marker, kBlock, &done);
    const FRESULT closed = f_close(&f);
    if (r == FR_OK) r = closed;
  }
  if (r == FR_OK && (r = f_mkdir(kData)) == FR_EXIST) r = FR_OK;
  Found top;
  const char (&name)[12] = parent == fs_.dirbase ? kFolderName : kMarkerName;
  if (r != FR_OK || !flushWindow() || !findEntry(parent, name, top) ||
      !findEntry(parent == fs_.dirbase ? top.cluster : parent, kMarkerName, file)) {
    rollback();
    return false;
  }
  journal_ = sectorOf(file.cluster) + 1;
  // If the parent folder had to grow, its new part becomes visible through the FAT entry of the old end.
  const uint32_t first = find(top.sector) >= 0 ? top.sector : fs_.fatbase + last / 128;
  if (!finish(first, 0, true) || stuck_) {
    if (!stuck_) journal_ = 0;
    return false;
  }
  return true;
}
bool Disk::commitRemoval() {
  Found folder;
  uint32_t last = 0;
  if (!flushWindow()) { rollback(); return false; }
  // The journal must stay reachable until its last sector is in place. Its own folder sector is therefore
  // not changed if the whole folder goes away, and changed last if the folder stays for other files in it.
  uint8_t data[kBlock];
  const bool stays = findEntry(fs_.dirbase, kFolderName, folder);
  for (uint32_t i = 0; i < count_ && !last; i++) {
    if (entries_[i].sector < fs_.database || !rawRead(entries_[i].sector, data, 1)) continue;
    const char (&name)[12] = stays ? kMarkerName : kFolderName;
    for (size_t e = 0; e < kBlock; e += 32) if (!std::memcmp(data + e, name, 11)) last = entries_[i].sector, folder.cluster = get16(data + e + 20) << 16 | get16(data + e + 26);
  }
  if (!last) { rollback(); return false; }
  if (!stays) {
    const uint32_t from = sectorOf(folder.cluster);
    for (uint32_t i = 0; i < count_;) {
      if (entries_[i].sector - from >= fs_.csize) { i++; continue; }
      std::memmove(payload(i), payload(i + 1), (count_ - i - 1) * kBlock);
      std::copy(entries_ + i + 1, entries_ + count_, entries_ + i);
      count_--;
    }
  }
  if (!finish(0, last, false) || stuck_) return false;
  journal_ = 0;
  return true;
}

// ---- Space --------------------------------------------------------------------------
bool Disk::shortenTo(uint32_t cluster, uint32_t sectors, uint32_t& bytes) {
  uint8_t data[kBlock];
  uint32_t loaded = 0, starts[kRoom] = {}, runs = 0;
  bytes = 0;
  sectors = std::clamp<uint32_t>(sectors, 1, kRoom);
  for (uint32_t i = 0; cluster >= 2 && cluster < fs_.n_fatent; i++) {
    if (i >= fs_.n_fatent) return false;  // a circle
    const uint32_t at = fs_.fatbase + cluster / 128;
    if (at != loaded) {
      if (!read(at, data, 1)) return false;
      loaded = at;
      starts[runs++ % sectors] = i;
    }
    cluster = get32(data + cluster % 128 * 4) & 0x0FFFFFFF;
  }
  if (runs > sectors) bytes = starts[runs % sectors] * clusterBytes();
  return true;
}
bool Disk::atLeast(uint64_t bytes) {
  if (!open_ || gone_) return false;
  if (freeCertain_) return freeBytes() >= bytes;
  if (count_ && !flushWindow()) return false;         // changes of a recording that are not on the card yet
  const uint64_t need = (bytes + clusterBytes() - 1) / clusterBytes();
  const bool stated = fs_.free_clst <= fs_.n_fatent - 2;   // then FatFs keeps it up to date, right or wrong
  // What the last look found, less what was used since.
  if (stated && scanFound_ && int64_t(scanFound_) + fs_.free_clst - scanStated_ >= int64_t(need)) return true;
  const uint32_t sectors = (fs_.n_fatent + 127) / 128;
  if (scanFrom_ >= sectors) scanFrom_ = fs_.last_clst < fs_.n_fatent ? fs_.last_clst / 128 : 0;
  // Most cards have room near the last place used: one sector is enough. The unused part of the journal's
  // memory makes the rest faster.
  uint8_t one[kBlock];
  uint8_t* const spare = count_ < kRoom ? payload(count_) : one;
  const uint32_t most = std::max<uint32_t>(1, kRoom - count_), from = scanFrom_;
  uint32_t found = 0, first = UINT32_MAX;
  for (uint32_t i = 0, n = 1; i < sectors; i += n, n = i < 4 ? 1 : most) {
    if (found >= 2 * need) {                           // more than asked, so that this is rarely needed
      scanFrom_ = first, scanFound_ = found, scanStated_ = fs_.free_clst;
      return true;
    }
    const uint32_t s = (from + i) % sectors;
    n = std::min({n, sectors - s, sectors - i});
    if (!read(fs_.fatbase + s, spare, n)) return false;
    for (uint32_t e = 0; e < n * 128 && s * 128 + e < fs_.n_fatent; e++) {
      if ((get32(spare + 4 * e) & 0x0FFFFFFF) == 0) found++, first = std::min(first, s + e / 128);
    }
  }
  // Every entry was looked at, so this is the exact number: never do that again.
  if (stated || !count_) {
    savedFree_ += found - fs_.free_clst;               // what rollback() returns to is wrong by the same amount
    fs_.free_clst = found, fs_.fsi_flag |= 1, freeCertain_ = true;
  }
  return found >= need;
}
bool Disk::countStep(uint8_t* scratch, uint32_t sectors) {
  if (freeCertain_ || !open_ || gone_) return true;
  if (count_) return false;
  if (!countAt_ || countChange_ != changes_) countAt_ = 0, countFree_ = 0, countChange_ = changes_;
  const uint32_t total = (fs_.n_fatent + 127) / 128;
  sectors = std::min(sectors, total - countAt_);
  if (!rawRead(fs_.fatbase + countAt_, scratch, sectors)) return gone_;
  for (uint32_t e = 0; e < sectors * 128 && countAt_ * 128 + e < fs_.n_fatent; e++) {
    countFree_ += (get32(scratch + 4 * e) & 0x0FFFFFFF) == 0;
  }
  countAt_ += sectors;
  if (countAt_ < total) return false;
  countAt_ = 0;
  fs_.free_clst = countFree_, freeCertain_ = true;
  if (fs_.fsi_flag & 0x80 || info_.readOnly || !begin()) return true;
  if (stamp()) commit();
  else rollback();
  return true;
}
bool Disk::stamp() {
  if (fs_.fsi_flag & 0x80) return true;   // a card without FSInfo: nothing to keep the count in
  uint8_t info[kBlock] = {};              // as FatFs writes it; write() adds the stamp
  put32(info, 0x41615252), put32(info + 484, 0x61417272), put32(info + 488, fs_.free_clst);
  put32(info + 492, fs_.last_clst), put32(info + 508, 0xAA550000);
  if (!flushWindow() || !write(fs_.volbase + 1, info, 1)) return false;
  fs_.fsi_flag = 0, fs_.winsect = 0xFFFFFFFF;
  changedOutside_ = false;
  return true;
}
bool Disk::countAll() {
  uint8_t data[kBlock];
  uint32_t found = 0;
  for (uint32_t s = 0; s < (fs_.n_fatent + 127) / 128; s++) {
    if (!rawRead(fs_.fatbase + s, data, 1)) return false;
    for (uint32_t e = 0; e < 128 && s * 128 + e < fs_.n_fatent; e++) found += (get32(data + 4 * e) & 0x0FFFFFFF) == 0;
  }
  fs_.free_clst = found, freeCertain_ = true;
  return true;
}

}  // namespace services

// ---- Called by FatFs -----------------------------------------------------------------
extern "C" {
DSTATUS disk_initialize(BYTE) { return services::active ? 0 : STA_NOINIT; }
DSTATUS disk_status(BYTE) { return !services::active ? STA_NOINIT : services::active->readOnly() ? STA_PROTECT : 0; }
DRESULT disk_read(BYTE, BYTE* data, LBA_t sector, UINT count) {
  return services::active && services::active->read(sector, data, uint32_t(count)) ? RES_OK : RES_ERROR;
}
DRESULT disk_write(BYTE, const BYTE* data, LBA_t sector, UINT count) {
  return services::active && services::active->write(sector, data, uint32_t(count)) ? RES_OK : RES_ERROR;
}
DRESULT disk_ioctl(BYTE, BYTE command, void*) {
  // FatFs asks for a flush after every operation. Only commit() needs one.
  return command == CTRL_SYNC ? RES_OK : RES_PARERR;
}
DWORD get_fattime(void) { return services::active ? services::active->fatTime() : 0; }
}
