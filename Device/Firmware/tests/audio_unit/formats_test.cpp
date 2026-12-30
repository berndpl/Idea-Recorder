// WAV, PNG and screenshot names.
#include <cstring>
#include <random>
#include <regex>
#include <vector>

#include "core/audio/wav.h"
#include "core/image/png.h"
#include "core/model/screenshot_name.h"
#include "tests/check.h"

namespace {
std::optional<audio::WavData> parse(const std::string& file) {
  return audio::parseWav(uint32_t(file.size()), [&](uint32_t at, void* out, size_t n) {
    if (at > file.size() || n > file.size() - at) return false;
    std::memcpy(out, &file[at], n);
    return true;
  });
}
std::string wav(uint32_t samples) {
  const auto h = audio::wavHeader(samples);
  return std::string(h.begin(), h.end()) + std::string(samples * 2, 'x');
}
uint32_t big(const std::string& s, size_t at) {
  uint32_t v = 0;
  for (size_t i = 0; i < 4; i++) v = v << 8 | uint8_t(s[at + i]);
  return v;
}
}  // namespace

TEST(REQ_REC_1_wav_header_is_16_bit_mono_16_kHz) {
  static const uint8_t expected[44] = {'R','I','F','F', 0x34,0x7D,0,0, 'W','A','V','E', 'f','m','t',' ', 16,0,0,0, 1,0, 1,0,
                                       0x80,0x3E,0,0, 0,0x7D,0,0, 2,0, 16,0, 'd','a','t','a', 0x10,0x7D,0,0};
  CHECK(!std::memcmp(audio::wavHeader(16008).data(), expected, 44));
}
TEST(REQ_PLY_1_whole_wav_is_accepted_and_extra_chunks_are_skipped) {
  auto w = parse(wav(500));
  CHECK(w && w->offset == 44 && w->samples == 500);
  std::string padded = wav(500);
  padded.insert(36, std::string("junk\x05\0\0\0", 8) + "abcde" + '\0');   // odd size, then one filling byte
  w = parse(padded);
  CHECK(w && w->offset == 58 && w->samples == 500);
}
TEST(REQ_PLY_1_damaged_wav_is_refused) {
  const std::string good = wav(500);
  CHECK(!parse("") && !parse("RIFF") && !parse(good.substr(0, 43)));
  CHECK(!parse(good.substr(0, good.size() - 2)));                         // cut off
  CHECK(!parse(wav(0)));
  for (size_t at : {0, 8, 12, 16, 20, 22, 24, 32, 34, 36, 43}) {
    std::string bad = good;
    bad[at] = char(bad[at] ^ 0x40);
    CHECK(!parse(bad));
  }
  std::string odd = good;
  odd[40] = char(odd[40] - 1);
  CHECK(!parse(odd));
}
TEST(wav_parser_stands_random_damage) {
  std::mt19937 random(11);
  for (int round = 0; round < 20000; round++) {
    std::string file = wav(random() % 40);
    for (uint32_t k = random() % 6; k; k--) file[random() % file.size()] = char(random());
    if (random() % 4 == 0) file.resize(random() % (file.size() + 1));
    if (const auto w = parse(file)) CHECK(w->samples && w->offset + uint64_t(w->samples) * 2 <= file.size());
  }
}
TEST(png_holds_the_picture_bit_for_bit) {
  gfx::Canvas canvas;
  std::mt19937 random(5);
  for (int i = 0; i < 9000; i++) canvas.set(int(random() % 200), int(random() % 200), true);
  const std::string file = image::png(canvas);
  CHECK(!file.compare(0, 8, "\x89PNG\r\n\x1a\n"));
  std::string packed;
  size_t at = 8;
  std::string order;
  while (at < file.size()) {
    const uint32_t size = big(file, at);
    uint32_t crc = ~0u;
    for (size_t i = at + 4; i < at + 8 + size; i++)
      for (int bit = 0; bit < 8; bit++) crc = (crc >> 1) ^ (((crc ^ (uint32_t(uint8_t(file[i])) >> bit)) & 1) ? 0xEDB88320u : 0);
    CHECK_EQ(big(file, at + 8 + size), ~crc);
    order += file.substr(at + 4, 4);
    if (file.substr(at + 4, 4) == "IDAT") packed = file.substr(at + 8, size);
    if (file.substr(at + 4, 4) == "IHDR") CHECK(file.substr(at + 8, size) == std::string("\0\0\0\xC8\0\0\0\xC8\x01\0\0\0\0", 13));
    at += 12 + size;
  }
  CHECK(at == file.size() && order == "IHDRIDATIEND");
  CHECK_EQ(packed.size(), size_t(2 + 5 + 5200 + 4));
  CHECK(big(std::string("\0\0", 2) + packed.substr(0, 2), 0) % 31 == 0 && packed[2] == 1);
  CHECK(!packed.compare(3, 4, std::string("\x50\x14\xAF\xEB", 4)));
  uint32_t a = 1, b = 0;
  for (size_t i = 0; i < 5200; i++) a = (a + uint8_t(packed[7 + i])) % 65521, b = (b + a) % 65521;
  CHECK_EQ(big(packed, 5207), b << 16 | a);
  bool same = true;
  for (size_t y = 0; y < 200; y++)
    for (size_t x = 0; x < 200; x++) {
      same &= packed[7 + y * 26] == 0;
      const bool white = uint8_t(packed[7 + y * 26 + 1 + x / 8]) >> (7 - x % 8) & 1;
      same &= white != canvas.black(int(x), int(y));
    }
  CHECK(same);
}
TEST(X_READ_7_screenshot_names_match_what_the_app_expects) {
  using model::screenshotName;
  CHECK_EQ(screenshotName(42, 1799141400, "Home"), "screenshot-0042-20270105-0930-home.png");
  CHECK_EQ(screenshotName(7, 0, "Note menu"), "screenshot-0007-note-menu.png");
  CHECK_EQ(screenshotName(7, 0, ""), "screenshot-0007.png");
  CHECK_EQ(screenshotName(7, 0, " --\xC3\x84--/..x "), "screenshot-0007-x.png");
  const std::regex rule("^screenshot-[0-9]{4,20}(-[a-z0-9]+)*\\.png$");
  std::mt19937 random(9);
  for (int i = 0; i < 3000; i++) {
    std::string label;
    for (uint32_t k = random() % 80; k; k--) label += random() % 3 ? char('a' + random() % 26) : char(random());
    const std::string name = screenshotName(i % 5 ? random() : random() % 10000, i % 2 ? int64_t(random()) * 90 : 0, label);
    CHECK(std::regex_match(name, rule) && name.size() <= 63 && model::validScreenshotName(name));
  }
}
TEST(X_READ_7_other_names_are_refused) {
  for (const char* bad : {"", "screenshot-.png", "screenshot-123.png", "screenshot-123456789012345678901.png", "screenshot-1234-.png",
                          "screenshot-1234--a.png", "screenshot-1234a.png", "screenshot-1234-A.png", "screenshot-1234-a/b.png",
                          "../screenshot-1234.png", "screenshot-1234.png ", "screenshot-1234-a.jpg", "screenshot.png",
                          "screenshot-1234-aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa.png"})
    CHECK(!model::validScreenshotName(bad));
  CHECK(model::validScreenshotName("screenshot-1234.png") && model::validScreenshotName("screenshot-12345678901234567890-a-9.png"));
}
