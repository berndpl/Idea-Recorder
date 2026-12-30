#include "core/audio/wav.h"

#include <cstring>

namespace audio {

namespace {
void put(uint8_t* at, uint32_t v, int bytes) { for (int i = 0; i < bytes; i++) at[i] = uint8_t(v >> (8 * i)); }
uint32_t get(const uint8_t* at, int bytes) {
  uint32_t v = 0;
  for (int i = 0; i < bytes; i++) v |= uint32_t(at[i]) << (8 * i);
  return v;
}
}  // namespace

std::array<uint8_t, kWavHeader> wavHeader(uint32_t samples) {
  std::array<uint8_t, kWavHeader> h{};
  std::memcpy(&h[0], "RIFF", 4), put(&h[4], samples * 2 + 36, 4), std::memcpy(&h[8], "WAVEfmt ", 8);
  put(&h[16], 16, 4), put(&h[20], 1, 2), put(&h[22], 1, 2), put(&h[24], kRate, 4), put(&h[28], kRate * 2, 4);
  put(&h[32], 2, 2), put(&h[34], 16, 2), std::memcpy(&h[36], "data", 4), put(&h[40], samples * 2, 4);
  return h;
}

std::optional<WavData> parseWav(uint32_t fileSize, const ReadAt& readAt) {
  uint8_t b[16];
  if (fileSize < kWavHeader || !readAt(0, b, 12) || std::memcmp(b, "RIFF", 4) || std::memcmp(b + 8, "WAVE", 4)) return {};
  if (get(b + 4, 4) > fileSize - 8) return {};
  bool format = false;
  uint32_t at = 12;
  // A damaged file must not keep us searching: no real one has more than a handful of chunks.
  for (int chunk = 0; chunk < 16 && fileSize - at >= 8; chunk++) {
    if (!readAt(at, b, 8)) return {};
    at += 8;
    const uint32_t size = get(b + 4, 4);
    if (size > fileSize - at) return {};
    if (!std::memcmp(b, "fmt ", 4)) {
      if (size < 16 || !readAt(at, b, 16)) return {};
      if (get(b, 2) != 1 || get(b + 2, 2) != 1 || get(b + 4, 4) != kRate || get(b + 12, 2) != 2 || get(b + 14, 2) != 16) return {};
      format = true;
    } else if (!std::memcmp(b, "data", 4)) {
      if (!format || size < 2 || size % 2) return {};
      return WavData{at, size / 2};
    }
    const uint32_t step = size + (size & 1);   // chunks start at even positions
    if (step > fileSize - at) return {};
    at += step;
  }
  return {};
}

}  // namespace audio
