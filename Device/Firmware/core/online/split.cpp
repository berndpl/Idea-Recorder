#include "core/online/split.h"

#include "core/audio/wav.h"

#include <algorithm>
#include <cstring>

#include "core/text/text.h"

namespace online {
namespace {
constexpr uint32_t kFrame = kRate / 50;          // 20 ms
constexpr int kQuiet = 12;                       // frames in a row that should be quiet: 240 ms, a pause between words

uint32_t le(const uint8_t* p, int bytes) {
  uint32_t v = 0;
  for (int i = bytes; i-- > 0;) v = v << 8 | p[i];
  return v;
}

bool readAll(net::Source& s, uint32_t offset, uint8_t* data, size_t size) {
  while (size) {
    const int n = s.read(offset, data, size);
    if (n <= 0) return false;
    offset += uint32_t(n), data += n, size -= size_t(n);
  }
  return true;
}
}  // namespace

bool readWave(net::Source& s, Wave& out) {
  uint8_t h[24];
  const uint32_t size = s.size();
  if (size < kWaveHeader || !readAll(s, 0, h, 12) || std::memcmp(h, "RIFF", 4) || std::memcmp(h + 8, "WAVE", 4)) return false;
  bool format = false;
  uint32_t at = 12;
  for (int chunks = 0; chunks < 32 && at <= size - 8; chunks++) {
    if (!readAll(s, at, h, 8)) return false;
    const uint32_t length = le(h + 4, 4), left = size - at - 8;
    if (!std::memcmp(h, "fmt ", 4)) {
      if (length < 16 || left < 16 || !readAll(s, at + 8, h, 16)) return false;
      format = le(h, 2) == 1 && le(h + 2, 2) == 1 && le(h + 4, 4) == kRate && le(h + 14, 2) == 16;
      if (!format) return false;
    } else if (!std::memcmp(h, "data", 4)) {
      out = {at + 8, std::min(length, left) / 2};
      return format;
    }
    if (length >= left) return false;
    at += 8 + length + (length & 1);
  }
  return false;
}

std::string waveHeader(uint32_t samples) {
  const auto h = audio::wavHeader(samples);
  return {h.begin(), h.end()};
}

int partsOf(uint32_t samples) { return samples <= kWhole ? 1 : int((samples - kWhole + kPart - 1) / kPart) + 1; }

bool nextPart(net::Source& s, const Wave& w, uint32_t from, uint8_t* buffer, size_t size, const std::function<bool()>& cancelled, Span& out) {
  if (from >= w.samples) return false;
  // The rest goes in one piece when it is short enough, so no tiny last part arises.
  if (w.samples - from <= kWhole) return out = {from, w.samples - from}, true;
  const uint32_t first = from + kPart - kReach, frames = 2 * kReach / kFrame;
  uint32_t loud[kQuiet] = {};                    // a ring of the last frames
  uint64_t sum = 0, best = UINT64_MAX;
  uint32_t cut = from + kPart, bestAway = UINT32_MAX;
  static_assert(kFrame * 2 <= 1024);
  for (uint32_t f = 0; f < frames;) {
    if (cancelled()) return false;
    const uint32_t many = std::min(frames - f, uint32_t(size / (kFrame * 2)));
    if (!many || !readAll(s, w.offset + (first + f * kFrame) * 2, buffer, many * kFrame * 2)) return false;
    for (uint32_t i = 0; i < many; i++, f++) {
      uint32_t level = 0;
      for (uint32_t k = 0; k < kFrame; k++) {
        const int v = int16_t(le(buffer + (i * kFrame + k) * 2, 2));
        level += uint32_t(v < 0 ? -v : v);
      }
      sum += level, sum -= loud[f % kQuiet], loud[f % kQuiet] = level;
      if (f + 1 < kQuiet) continue;
      const uint32_t middle = first + (f + 1) * kFrame - kQuiet * kFrame / 2;
      const uint32_t target = from + kPart, away = middle > target ? middle - target : target - middle;
      if (sum < best || (sum == best && away < bestAway)) best = sum, bestAway = away, cut = middle;
    }
  }
  out = {from, cut - from};
  return true;
}

std::string trimmed(std::string_view s) {
  static const char space[] = " \t\r\n";
  const size_t a = s.find_first_not_of(space);
  return a == std::string_view::npos ? std::string() : std::string(s.substr(a, s.find_last_not_of(space) - a + 1));
}

static bool dense(uint32_t c) {                  // scripts written without spaces
  return (c >= 0x3000 && c < 0x3100) || (c >= 0x3400 && c < 0xA000) || (c >= 0xF900 && c < 0xFB00) || (c >= 0xFF00 && c < 0xFFF0);
}

std::string joinTexts(const std::vector<std::string>& texts) {
  std::string out;
  for (const std::string& raw : texts) {
    const std::string t = trimmed(raw);
    if (t.empty()) continue;
    if (!out.empty()) {
      size_t last = out.size() - 1, first = 0;
      while (last > 0 && (uint8_t(out[last]) & 0xC0) == 0x80) last--;
      if (!dense(text::next(out, last)) || !dense(text::next(t, first))) out += ' ';
    }
    out += t;
  }
  return out;
}

}  // namespace online
