// A simulated card: sectors in memory, copied only when written, so that a thousand copies of a card cost
// little. Every sector write is counted and is a possible point of a power cut.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "platform/platform.h"

namespace sim {

class World;
using Sector = std::array<uint8_t, platform::kSector>;

// The contents of a card. Copying shares all sectors.
class Image {
 public:
  explicit Image(uint32_t sectors = 0) : sectors_(sectors) {}
  uint32_t sectors() const { return sectors_; }
  const uint8_t* at(uint32_t sector) const;            // zeros if never written
  void set(uint32_t sector, const uint8_t* data);
  bool same(const Image& other) const;                 // byte for byte
  bool blank(uint32_t sector) const { return !pages_.count(sector); }
  bool sameSector(const Image& other, uint32_t sector) const { return page(sector) == other.page(sector); }
  bool save(const std::string& path) const;            // a sparse file
  bool load(const std::string& path);
  template <class F> void each(F f) const { for (auto& [n, p] : pages_) f(n, *p); }
 private:
  const Sector* page(uint32_t sector) const;
  uint32_t sectors_ = 0;
  std::unordered_map<uint32_t, std::shared_ptr<Sector>> pages_;
};

// For tests only: the firmware has no way to format a card.
struct Format {
  uint32_t megabytes = 4096;               // sparse: costs nothing. FAT32 needs at least 65,525 clusters
  uint32_t sectorsPerCluster = 64;
  bool partition = true;                               // with a partition table, as cards are sold
  bool freeCount = true;                               // a valid count in FSInfo
};
Image formatFat32(const Format& f = {});

struct Write { uint32_t sector; Sector data; };

class Card final : public platform::Card {
 public:
  explicit Card(Image contents = Image()) : image(std::move(contents)) {}
  // In a simulated device: accesses take simulated time, and a cut switches the whole device off. The card
  // holds an empty, formatted card; put another one in with `image`.
  explicit Card(World& world);

  Image image;
  // Faults. Changed only while no other task uses the card.
  bool present = true, readOnly = false, writeErrors = false;
  struct Range { uint32_t from, to; };
  std::vector<Range> badReads, badWrites;              // first sector and the one after the last
  int64_t cutAfter = -1;                               // sector writes until power fails; -1 never
  enum class Last : uint8_t { Whole, Half, Lost } last = Last::Whole;   // what became of the last one
  std::function<void()> onCut;                         // power fails: does not return in a simulated device
  // Delay model: called with the time each access would take.
  std::function<void(int64_t microseconds)> wait;
  int64_t accessUs = 500, sectorUs = 50;

  // Counters, kept here and not by the firmware.
  uint64_t reads = 0, writes = 0, readCalls = 0, writeCalls = 0;
  std::vector<Write>* log = nullptr;                   // every sector written, in order
  bool off() const { return off_; }
  bool busy = false;                                   // inside this class: its own memory is not the firmware's

  bool open(platform::CardInfo& info) override;
  void close() override { open_ = false; }
  bool read(uint32_t sector, uint8_t* data, uint32_t count) override;
  bool write(uint32_t sector, const uint8_t* data, uint32_t count) override;
  bool flush() override { return open_ && present && !off_; }

 private:
  bool usable(uint32_t sector, uint32_t count);
  void cut();
  World* world_ = nullptr;
  void delay(uint32_t count) { if (wait) wait(accessUs + sectorUs * int64_t(count)); }
  bool open_ = false, off_ = false;
};

}  // namespace sim
