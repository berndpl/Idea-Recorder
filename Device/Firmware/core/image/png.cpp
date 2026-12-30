#include "core/image/png.h"

namespace image {

namespace {
void put(std::string& out, uint32_t v) { for (int shift = 24; shift >= 0; shift -= 8) out += char(v >> shift); }

void chunk(std::string& out, const char* type, const std::string& data) {
  put(out, uint32_t(data.size()));
  const size_t from = out.size();
  out.append(type, 4), out += data;
  uint32_t crc = ~0u;
  for (size_t i = from; i < out.size(); i++) {
    crc ^= uint8_t(out[i]);
    for (int bit = 0; bit < 8; bit++) crc = crc >> 1 ^ (crc & 1 ? 0xEDB88320u : 0);
  }
  put(out, ~crc);
}
}  // namespace

std::string png(const gfx::Canvas& canvas) {
  constexpr uint32_t kRow = gfx::kStride + 1, kRaw = kRow * gfx::kSize;   // each row begins with "no filter"
  static_assert(kRaw <= 0xFFFF, "one stored block holds the whole picture");
  std::string out("\x89PNG\r\n\x1a\n", 8), head, body;
  out.reserve(kRaw + 80), body.reserve(kRaw + 11);
  put(head, gfx::kSize), put(head, gfx::kSize);
  head += '\x01', head.append(4, '\0');                                   // one bit, grey, 1 is white
  body += '\x78', body += '\x01', body += '\x01';                         // zlib, last block, stored
  body += char(kRaw & 255), body += char(kRaw >> 8), body += char(~kRaw & 255), body += char(~kRaw >> 8 & 255);
  uint32_t a = 1, b = 0;                                                  // Adler-32
  for (uint32_t i = 0; i < kRaw; i++) {
    const uint32_t x = i % kRow;
    const uint8_t v = x ? canvas.data()[i / kRow * gfx::kStride + x - 1] : uint8_t(0);
    body += char(v), a = (a + v) % 65521, b = (b + a) % 65521;
  }
  put(body, b << 16 | a);
  chunk(out, "IHDR", head), chunk(out, "IDAT", body), chunk(out, "IEND", {});
  return out;
}

}  // namespace image
