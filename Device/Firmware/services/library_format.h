// The bytes the note library keeps on the card. Private to services/library*.cpp. All numbers are little-endian; every record ends in a checksum.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "core/model/note.h"

namespace services {

constexpr size_t kBlock = 512;  // one card sector: the unit that is written whole

uint32_t crc32(const void* data, size_t size, uint32_t before = 0);
void put16(uint8_t* p, uint32_t v);
void put32(uint8_t* p, uint32_t v);
void put64(uint8_t* p, uint64_t v);
uint32_t get16(const uint8_t* p);
uint32_t get32(const uint8_t* p);
uint64_t get64(const uint8_t* p);
// The longest beginning of `s` that fits and does not split a UTF-8 character.
std::string_view cutText(std::string_view s, size_t bytes);

// ---- WAV --------------------------------------------------------------------
// The header fills one sector: format, creation time (LIST/INFO/ICRD), padding (JUNK), then the sound.
// So a checkpoint changes one sector that holds no sound, the sound is sector-aligned for fast writes,
// and the creation time can be read back from the recording if the list is lost.
constexpr uint32_t kWavHeader = 512;
void makeWavHeader(uint8_t (&out)[kWavHeader], uint32_t samples, int64_t createdUtc);
// The creation time in the first bytes of a recording made by this library, or 0.
int64_t createdFrom(const uint8_t (&header)[kWavHeader]);

// ---- One line of the list -----------------------------------------------------
void packRow(uint8_t (&out)[kBlock], const model::Note& note);
bool unpackRow(const uint8_t* in, uint32_t number, model::Note& note);

// ---- Kept totals and counters ---------------------------------------------------
struct Kept {
  uint32_t highest = 0;         // highest number ever used; never goes down
  uint32_t recording = 0;       // the recording in progress, or 0
  uint32_t screenshot = 0;      // last screenshot counter given out
  uint32_t erasing = 0;         // 1 while everything is being erased: the next start completes it
  uint64_t parts[6] = {};       // bytes by Part
  uint64_t screenshots = 0;     // bytes
};
void packKept(uint8_t (&out)[kBlock], const Kept& kept);
bool unpackKept(const uint8_t* in, Kept& kept);

// ---- Which numbers exist: one bit each ------------------------------------------
constexpr size_t kAliveBytes = 504;                 // in each sector
void packAlive(uint8_t (&out)[kBlock], const uint8_t* bits);
bool unpackAlive(const uint8_t* in, uint8_t* bits);

// ---- Text parts and private files: a short header, then the bytes ------------------
constexpr size_t kPartHeader = 32;
void packPart(uint8_t (&out)[kPartHeader], std::string_view data);
bool unpackPart(const uint8_t* in, uint32_t& length, uint32_t& crc);

}  // namespace services
