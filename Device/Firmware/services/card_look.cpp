// Offsets: Microsoft Extensible Firmware Initiative FAT32 File System Specification 1.03, sections 3, 4 and 6.
#include "services/card_look.h"

#include <cstring>

namespace services {
namespace {
constexpr uint32_t kMostClusters = 256;         // of the top folder: a damaged chain must end somewhere
uint32_t le(const uint8_t* p, int bytes) {
  uint32_t v = 0;
  for (int i = bytes; i--;) v = v << 8 | p[i];
  return v;
}
bool volume(const uint8_t* s) {
  const uint32_t per = s[13];
  return s[510] == 0x55 && s[511] == 0xAA && le(s + 11, 2) == platform::kSector && per && !(per & (per - 1)) && s[16] && !le(s + 22, 2) && le(s + 36, 4);
}
}  // namespace

CardLook lookAtCard(platform::Card& card) {
  CardLook r;
  uint8_t s[platform::kSector];
  if (!card.read(0, s, 1)) return r;
  r.readable = true;
  uint32_t first = 0;
  if (!volume(s)) {                                  // a partition table: the volume is in its first entry
    if (s[510] != 0x55 || s[511] != 0xAA) return r;
    first = le(s + 454, 4);
    if (!first || !card.read(first, s, 1) || !volume(s)) return r;
  }
  const uint32_t per = s[13], fat = first + le(s + 14, 2), data = fat + s[16] * le(s + 36, 4);
  uint32_t cluster = le(s + 44, 4);
  r.fat32 = true;
  for (uint32_t n = 0; n < kMostClusters && cluster >= 2 && cluster < 0x0FFFFFF8; n++) {
    for (uint32_t i = 0; i < per; i++) {
      if (!card.read(data + (cluster - 2) * per + i, s, 1)) return r.readable = false, r;
      for (const uint8_t* e = s; e < s + sizeof s; e += 32) {
        if (!e[0]) return r;                         // nothing follows
        // Long names, removed entries, the card's name, and what a computer leaves behind hidden or as "system".
        if (e[0] == 0xE5 || e[11] & 0x0E || !std::memcmp(e, "SYSTEM~1", 8)) continue;
        r.entries++;
      }
    }
    if (!card.read(fat + cluster / 128, s, 1)) return r.readable = false, r;
    cluster = le(s + cluster % 128 * 4, 4) & 0x0FFFFFFF;
  }
  return r;
}

}  // namespace services
