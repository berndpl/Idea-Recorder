// The card as a file system that survives a power cut at any sector.
//
// Why not only "write a new file, then rename": FatFs changes several sectors for one rename, delete or
// growing folder. A cut between them loses space for ever, and can leave a folder that points into
// uninitialized data. So every change goes through a small redo journal that lies *below* FatFs:
//
//  - Sound and text go straight into clusters that are free on the card. Nothing refers to them yet.
//  - Every other changed sector (folder entries, FAT, FSInfo, list, counters) is kept in memory.
//  - commit() writes these sectors with a checksum into one contiguous file, then to their real places,
//    then marks the journal empty. The next start repeats a complete journal and ignores an incomplete one.
//
// One transaction is therefore all or nothing, however many files it touches, and rollback() costs nothing.
// Price: each small sector is written twice, and a transaction can hold at most kRoom sectors.
//
// Not safe for several tasks: the note library holds its lock around every call.
#pragma once
#include <cstdint>

extern "C" {
#include "third_party/fatfs/ff.h"
}
#include "platform/platform.h"
#include "services/library_format.h"

namespace services {

class Disk {
 public:
  static constexpr uint32_t kRoom = 48;             // sectors in one transaction: 24 KB of memory
  enum class Mount : uint8_t {
    None,                                           // no card, unreadable, not FAT32 or damaged
    Blank,                                          // a good card without our folder
    Unmarked,                                       // our folder name, but no valid marker file in it
    Ours,
  };
  explicit Disk(platform::Board& board);
  ~Disk();
  Disk(const Disk&) = delete;
  Disk& operator=(const Disk&) = delete;

  Mount mount();                                    // completes an unfinished transaction first
  void unmount();
  bool readOnly() const { return info_.readOnly; }
  const platform::CardInfo& info() const { return info_; }
  bool gone() const { return gone_; }               // the card stopped answering
  bool changedOutside() const { return changedOutside_; }  // another computer wrote to the card since
  bool journaled() const { return journal_ != 0; }

  bool prepare();                                   // creates the marker and journal file, and /RECORDER/DATA
  bool begin();                                     // false: not writable now
  bool commit();                                    // false: nothing has changed
  bool commitRemoval();                             // commit() for the transaction that removes the journal itself
  void rollback();
  uint32_t used() const { return count_; }          // sectors held by the open transaction

  // Sectors behind the end of a growing recording belong to nobody else: write them straight away.
  void growing(bool on) { growing_ = on; }
  bool put(uint32_t sector, const uint8_t (&data)[kBlock]);  // replaces one sector of a file, in the transaction
  uint32_t sectorOf(uint32_t cluster) const { return fs_.database + (cluster - 2) * fs_.csize; }
  uint32_t clusterBytes() const { return uint32_t(fs_.csize) * kBlock; }
  // Largest file size that leaves a remainder touching at most `sectors` sectors of the FAT; 0 = all of it.
  bool shortenTo(uint32_t firstCluster, uint32_t sectors, uint32_t& bytes);

  uint64_t totalBytes() const { return uint64_t(fs_.n_fatent - 2) * clusterBytes(); }
  uint64_t freeBytes() const { return uint64_t(fs_.free_clst) * clusterBytes(); }
  void probe() { uint8_t data[kBlock]; rawRead(fs_.volbase, data, 1); }
  bool freeCertain() const { return freeCertain_; }
  void distrustCount() { freeCertain_ = false; }
  // Reads as little of the FAT as it needs. If that is all of it, the exact number is known from then on.
  bool atLeast(uint64_t bytes);
  bool countStep(uint8_t* scratch, uint32_t sectors);  // true when the count is finished
  bool countAll();
  bool stamp();                                     // in a transaction: FSInfo is ours again

  // Called by FatFs.
  bool read(uint32_t sector, uint8_t* data, uint32_t count);
  bool write(uint32_t sector, const uint8_t* data, uint32_t count);
  uint32_t fatTime();

 private:
  struct Entry { uint32_t sector = 0; };
  uint8_t* payload(uint32_t i) { return buffer_ + kBlock * (1 + i); }
  int find(uint32_t sector) const;
  bool keep(uint32_t sector, const uint8_t* data);
  bool isFree(uint32_t sector);                     // on the card, whatever the open transaction says
  bool rawRead(uint32_t sector, uint8_t* data, uint32_t count);
  bool rawWrite(uint32_t sector, const uint8_t* data, uint32_t count);
  bool flushWindow();
  bool finish(uint32_t first, uint32_t last, bool clear);
  bool apply(uint32_t first, uint32_t last, bool clear);
  bool applyOne(uint32_t i);
  bool replay();
  bool clearJournal();
  bool sound();
  uint32_t next(uint32_t cluster);
  struct Found { uint32_t sector = 0, cluster = 0; uint8_t attributes = 0; };
  bool findEntry(uint32_t folder, const char (&name)[12], Found& out, uint32_t* lastCluster = nullptr);
  uint32_t oldChecksum(uint32_t sector, bool& ok);

  platform::Board& board_;
  platform::Card& card_;
  platform::CardInfo info_;
  FATFS fs_{};
  bool open_ = false, gone_ = false, failed_ = false, stuck_ = false, growing_ = false;
  bool changedOutside_ = false, freeCertain_ = false;
  uint32_t journal_ = 0;                            // first sector of the journal, or 0
  uint8_t* buffer_ = nullptr;                       // header sector and kRoom sectors
  Entry entries_[kRoom];
  uint32_t count_ = 0;
  uint32_t savedFree_ = 0, savedLast_ = 0;
  uint32_t fatSector_ = 0;                          // the FAT sector in fat_
  uint8_t fat_[kBlock];
  struct Seen { uint32_t sector = 0, sum = 0; };
  Seen seen_[64];                                   // checksums of sectors as they are on the card
  uint32_t countAt_ = 0, scanFrom_ = 0, scanFound_ = 0, scanStated_ = 0, countFree_ = 0, countChange_ = 0, changes_ = 0;
};

}  // namespace services
