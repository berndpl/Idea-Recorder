#include "boards/sim/card.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <exception>

#include "boards/sim/world.h"

namespace sim {
namespace {
const Sector kZeros{};
void put16(uint8_t* p, uint32_t v) { p[0] = uint8_t(v), p[1] = uint8_t(v >> 8); }
void put32(uint8_t* p, uint32_t v) { put16(p, v), put16(p + 2, v >> 16); }
}  // namespace

const Sector* Image::page(uint32_t sector) const {
  const auto it = pages_.find(sector);
  return it == pages_.end() ? &kZeros : it->second.get();
}
const uint8_t* Image::at(uint32_t sector) const { return page(sector)->data(); }
void Image::set(uint32_t sector, const uint8_t* data) {
  // Always a new page: whoever shares the old one keeps it.
  auto p = std::make_shared<Sector>();
  std::memcpy(p->data(), data, platform::kSector);
  pages_[sector] = std::move(p);
}
bool Image::same(const Image& o) const {
  if (sectors_ != o.sectors_) return false;
  const auto covers = [](const Image& a, const Image& b) {
    return std::all_of(a.pages_.begin(), a.pages_.end(), [&](const auto& p) {
      const Sector* q = b.page(p.first);
      return p.second.get() == q || *p.second == *q;
    });
  };
  return covers(*this, o) && covers(o, *this);
}
bool Image::save(const std::string& path) const {
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  bool ok = true;
  for (auto& [n, p] : pages_) ok = ok && !std::fseek(f, long(n) * long(platform::kSector), SEEK_SET) && std::fwrite(p->data(), 1, p->size(), f) == p->size();
  if (page(sectors_ - 1) == &kZeros) ok = ok && !std::fseek(f, long(sectors_) * long(platform::kSector) - 1, SEEK_SET) && std::fputc(0, f) == 0;
  return !std::fclose(f) && ok;
}
bool Image::load(const std::string& path) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  pages_.clear();
  std::fseek(f, 0, SEEK_END);
  sectors_ = uint32_t(std::ftell(f) / long(platform::kSector));
  std::rewind(f);
  Sector s;
  bool ok = true;
  for (uint32_t n = 0; n < sectors_ && ok; n++) {
    ok = std::fread(s.data(), 1, s.size(), f) == s.size();
    if (ok && s != kZeros) set(n, s.data());
  }
  std::fclose(f);
  return ok;
}

// Written from the public description of FAT32: Microsoft, "FAT32 File System Specification", version 1.03.
Image formatFat32(const Format& f) {
  const uint32_t all = f.megabytes * 2048, start = f.partition ? 2048 : 0, volume = all - start, reserved = 32;
  uint32_t fat = 1;
  while (uint64_t(fat) * 128 < (volume - reserved - 2 * uint64_t(fat)) / f.sectorsPerCluster + 2) fat++;
  const uint32_t clusters = (volume - reserved - 2 * fat) / f.sectorsPerCluster;
  Image image(all);
  if (f.partition) {
    Sector m{};
    m[446 + 4] = 0x0C, put32(&m[446 + 8], start), put32(&m[446 + 12], volume), put16(&m[510], 0xAA55);
    image.set(0, m.data());
  }
  Sector b{};
  b[0] = 0xEB, b[1] = 0x58, b[2] = 0x90, std::memcpy(&b[3], "TESTCARD", 8);
  put16(&b[11], 512), b[13] = uint8_t(f.sectorsPerCluster), put16(&b[14], reserved), b[16] = 2, b[21] = 0xF8;
  put16(&b[24], 63), put16(&b[26], 255), put32(&b[28], start), put32(&b[32], volume), put32(&b[36], fat);
  put32(&b[44], 2), put16(&b[48], 1), put16(&b[50], 6), b[64] = 0x80, b[66] = 0x29, put32(&b[67], 0x20300102);
  std::memcpy(&b[71], "TEST       FAT32   ", 19), put16(&b[510], 0xAA55);
  Sector i{};
  put32(&i[0], 0x41615252), put32(&i[484], 0x61417272), put32(&i[508], 0xAA550000);
  put32(&i[488], f.freeCount ? clusters - 1 : 0xFFFFFFFF), put32(&i[492], f.freeCount ? 2 : 0xFFFFFFFF);
  for (uint32_t copy : {0u, 6u}) image.set(start + copy, b.data()), image.set(start + copy + 1, i.data());
  Sector t{};
  put32(&t[0], 0x0FFFFFF8), put32(&t[4], 0x0FFFFFFF), put32(&t[8], 0x0FFFFFFF);
  image.set(start + reserved, t.data()), image.set(start + reserved + fat, t.data());
  return image;
}

Card::Card(World& world) : image(formatFat32()), world_(&world) {
  wait = [&world](int64_t us) { world.sleep(us); };
  onCut = [&world] { world.off(); };
}
bool Card::usable(uint32_t sector, uint32_t count) {
  if (world_) {
    // Destructors of a device that has just lost its power must not reach the card any more.
    if (std::uncaught_exceptions()) return false;
    world_->check();
  }
  return open_ && present && !off_ && uint64_t(sector) + count <= image.sectors();
}
void Card::cut() {
  off_ = !world_, open_ = false, cutAfter = -1;
  if (onCut) onCut();
}

namespace {
struct Busy {
  explicit Busy(bool& b) : b_(b) { b_ = true; }
  ~Busy() { b_ = false; }
  bool& b_;
};
}  // namespace

bool Card::open(platform::CardInfo& info) {
  if (!present || off_) return false;
  open_ = true;
  info.bytes = uint64_t(image.sectors()) * platform::kSector;
  info.readOnly = readOnly;
  std::strcpy(info.type, info.bytes > 2ull << 30 ? "SDHC/XC" : "SDSC");
  return true;
}
bool Card::read(uint32_t sector, uint8_t* data, uint32_t count) {
  if (!usable(sector, count)) return false;
  readCalls++, reads += count;
  delay(count);
  for (const Range& r : badReads) if (sector < r.to && sector + count > r.from) return false;
  for (uint32_t i = 0; i < count; i++) std::memcpy(data + i * platform::kSector, image.at(sector + i), platform::kSector);
  return true;
}
bool Card::write(uint32_t sector, const uint8_t* data, uint32_t count) {
  if (!usable(sector, count) || readOnly || writeErrors) return false;
  const Busy inside(busy);
  writeCalls++;
  delay(count);
  for (const Range& r : badWrites) if (sector < r.to && sector + count > r.from) return false;
  for (uint32_t i = 0; i < count; i++) {
    const uint8_t* from = data + i * platform::kSector;
    if (cutAfter == 0) { cut(); return false; }
    if (cutAfter > 0 && --cutAfter == 0 && last != Last::Whole) {
      if (last == Last::Half) {
        Sector s;
        std::memcpy(s.data(), image.at(sector + i), s.size());
        std::memcpy(s.data(), from, s.size() / 2);
        image.set(sector + i, s.data());
      }
      writes++;
      cut();
      return false;
    }
    image.set(sector + i, from);
    writes++;
    if (log) {
      log->push_back({sector + i, {}});
      std::memcpy(log->back().data.data(), from, platform::kSector);
    }
    if (cutAfter == 0) { cut(); return false; }
  }
  return true;
}

}  // namespace sim
