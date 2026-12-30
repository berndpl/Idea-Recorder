#include "services/library_format.h"

#include "core/time/zone.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace services {

uint32_t crc32(const void* data, size_t size, uint32_t before) {
  // Four bits at a time: 64 bytes of table are enough at these sizes.
  static constexpr uint32_t kTable[16] = {
      0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
      0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C};
  const auto* p = static_cast<const uint8_t*>(data);
  uint32_t c = ~before;
  for (size_t i = 0; i < size; i++) {
    c = kTable[(c ^ p[i]) & 15] ^ (c >> 4);
    c = kTable[(c ^ (p[i] >> 4)) & 15] ^ (c >> 4);
  }
  return ~c;
}
void put16(uint8_t* p, uint32_t v) { p[0] = uint8_t(v), p[1] = uint8_t(v >> 8); }
void put32(uint8_t* p, uint32_t v) { put16(p, v), put16(p + 2, v >> 16); }
void put64(uint8_t* p, uint64_t v) { put32(p, uint32_t(v)), put32(p + 4, uint32_t(v >> 32)); }
uint32_t get16(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8; }
uint32_t get32(const uint8_t* p) { return get16(p) | get16(p + 2) << 16; }
uint64_t get64(const uint8_t* p) { return get32(p) | uint64_t(get32(p + 4)) << 32; }

std::string_view cutText(std::string_view s, size_t bytes) {
  if (s.size() <= bytes) return s;
  while (bytes && (uint8_t(s[bytes]) & 0xC0) == 0x80) bytes--;
  return s.substr(0, bytes);
}

// ---- WAV --------------------------------------------------------------------
namespace {
constexpr size_t kDate = 20;    // "2030-01-02T03:04:05Z"
int64_t parseDate(const uint8_t* p) {
  return timing::parseIsoUtc({reinterpret_cast<const char*>(p), kDate}).value_or(0);
}
}  // namespace

void makeWavHeader(uint8_t (&out)[kWavHeader], uint32_t samples, int64_t createdUtc) {
  std::memset(out, 0, sizeof out);
  const uint32_t bytes = samples * 2;
  std::memcpy(out, "RIFF", 4), put32(out + 4, kWavHeader - 8 + bytes), std::memcpy(out + 8, "WAVE", 4);
  std::memcpy(out + 12, "fmt ", 4), put32(out + 16, 16);
  put16(out + 20, 1), put16(out + 22, 1), put32(out + 24, 16000), put32(out + 28, 32000);
  put16(out + 32, 2), put16(out + 34, 16);
  size_t at = 36;
  if (createdUtc > 0 && createdUtc < 253402300800) {  // up to the year 9999, which four digits can hold
    std::memcpy(out + at, "LIST", 4), put32(out + at + 4, 4 + 8 + kDate + 2), std::memcpy(out + at + 8, "INFOICRD", 8);
    put32(out + at + 16, kDate + 1);
    std::memcpy(out + at + 20, timing::isoUtc(createdUtc).data(), kDate);
    at += 20 + kDate + 2;
  }
  std::memcpy(out + at, "JUNK", 4), put32(out + at + 4, uint32_t(kWavHeader - 8 - at - 8));
  std::memcpy(out + kWavHeader - 8, "data", 4), put32(out + kWavHeader - 4, bytes);
}

int64_t createdFrom(const uint8_t (&h)[kWavHeader]) {
  return std::memcmp(h + 36, "LIST", 4) || std::memcmp(h + 44, "INFOICRD", 8) ? 0 : parseDate(h + 56);
}

// ---- Records ------------------------------------------------------------------
namespace {
constexpr uint32_t kRow = 0x31574F52, kKept = 0x3154504B, kAlive = 0x31564C41, kPart = 0x31545250;  // ROW1 KPT1 ALV1 PRT1
constexpr size_t kTitle = 160, kCategory = 24, kPreview = 232;
void seal(uint8_t* block) { put32(block + kBlock - 4, crc32(block, kBlock - 4)); }
bool sealed(const uint8_t* block, uint32_t magic) {
  return get32(block) == magic && get32(block + kBlock - 4) == crc32(block, kBlock - 4);
}
void putText(uint8_t* length, uint8_t* to, std::string_view s, size_t room) {
  s = cutText(s, room);
  *length = uint8_t(s.size());
  std::memcpy(to, s.data(), s.size());
}
}  // namespace

void packRow(uint8_t (&out)[kBlock], const model::Note& n) {
  std::memset(out, 0, sizeof out);
  put32(out, kRow), put32(out + 4, n.number), put64(out + 8, uint64_t(n.created));
  put32(out + 16, n.samples), put32(out + 20, n.audioBytes);
  out[24] = uint8_t(n.text), out[25] = uint8_t(n.insights | n.formatted << 1 | n.compact << 2 | n.moments << 3), out[26] = n.attempts;
  put64(out + 28, uint64_t(n.retryAt));
  for (int i = 0; i < model::kWaveBars; i++) out[36 + i / 2] |= uint8_t(std::min<int>(n.wave[i], 15) << (i % 2 * 4));
  putText(out + 60, out + 64, n.title, kTitle);
  putText(out + 61, out + 224, n.category, kCategory);
  putText(out + 62, out + 248, n.preview, kPreview);
  put32(out + 480, n.formattedCost);              // zero, so not known, in lines written before 2026-12-26
  for (size_t i = 0; i < 3 && i < n.language.size(); i++) out[484 + i] = uint8_t(n.language[i]);   // likewise
  out[487] = uint8_t(n.translation);
  seal(out);
}
bool unpackRow(const uint8_t* in, uint32_t number, model::Note& n) {
  if (!sealed(in, kRow) || get32(in + 4) != number || in[24] > uint8_t(model::TextState::Failed)) return false;
  if (in[60] > kTitle || in[61] > kCategory || in[62] > kPreview) return false;
  n.number = number, n.created = int64_t(get64(in + 8)), n.samples = get32(in + 16), n.audioBytes = get32(in + 20);
  n.text = model::TextState(in[24]), n.insights = in[25] & 1, n.formatted = in[25] & 2, n.compact = in[25] & 4, n.moments = in[25] & 8;
  n.attempts = in[26], n.retryAt = int64_t(get64(in + 28));
  for (int i = 0; i < model::kWaveBars; i++) n.wave[i] = uint8_t(in[36 + i / 2] >> (i % 2 * 4) & 15);
  n.title.assign(reinterpret_cast<const char*>(in + 64), in[60]);
  n.category.assign(reinterpret_cast<const char*>(in + 224), in[61]);
  n.preview.assign(reinterpret_cast<const char*>(in + 248), in[62]);
  n.formattedCost = get32(in + 480);
  n.language.clear();
  for (size_t i = 0; i < 3 && in[484 + i]; i++) n.language += char(in[484 + i]);
  n.translation = in[487] <= uint8_t(model::Translation::Done) ? model::Translation(in[487]) : model::Translation::None;
  return true;
}

void packKept(uint8_t (&out)[kBlock], const Kept& k) {
  std::memset(out, 0, sizeof out);
  put32(out, kKept), put32(out + 4, k.highest), put32(out + 8, k.recording), put32(out + 12, k.screenshot);
  put32(out + 16, k.erasing), put64(out + 24, k.screenshots);
  for (int i = 0; i < 6; i++) put64(out + 32 + 8 * i, k.parts[i]);
  seal(out);
}
bool unpackKept(const uint8_t* in, Kept& k) {
  if (!sealed(in, kKept)) return false;
  k.highest = get32(in + 4), k.recording = get32(in + 8), k.screenshot = get32(in + 12);
  k.erasing = get32(in + 16), k.screenshots = get64(in + 24);
  for (int i = 0; i < 6; i++) k.parts[i] = get64(in + 32 + 8 * i);
  return true;
}

void packAlive(uint8_t (&out)[kBlock], const uint8_t* bits) {
  put32(out, kAlive), std::memcpy(out + 4, bits, kAliveBytes), seal(out);
}
bool unpackAlive(const uint8_t* in, uint8_t* bits) {
  if (!sealed(in, kAlive)) return false;
  std::memcpy(bits, in + 4, kAliveBytes);
  return true;
}

void packPart(uint8_t (&out)[kPartHeader], std::string_view data) {
  std::memset(out, 0, sizeof out);
  put32(out, kPart), put32(out + 4, uint32_t(data.size())), put32(out + 8, crc32(data.data(), data.size()));
  put32(out + 28, crc32(out, 28));
}
bool unpackPart(const uint8_t* in, uint32_t& length, uint32_t& crc) {
  length = get32(in + 4), crc = get32(in + 8);
  return get32(in) == kPart && get32(in + 28) == crc32(in, 28);
}

}  // namespace services
