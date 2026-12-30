#include "core/gfx/canvas.h"
#include "core/text/text.h"
#include "core/ui/format.h"
#include "tests/check.h"

static std::string lines(std::string_view s, int w) {
  std::string out;
  for (auto l : text::wrap(s, font::barlow_l, w)) out += std::string(s.substr(l.start, l.length)) + "|";
  return out;
}
TEST(wrap_at_words_and_breaks) {
  CHECK_EQ(lines("one two three", 200), std::string("one two three|"));
  const int w = text::width("one two", font::barlow_l);
  CHECK_EQ(lines("one two three", w), std::string("one two|three|"));
  CHECK_EQ(lines("a\n\nb\n", 200), std::string("a||b|"));
  CHECK_EQ(lines("", 200), std::string(""));
}
TEST(SCR_18_long_word_is_split_and_nothing_is_lost) {
  const std::string word(80, 'm');
  std::string joined;
  for (auto l : text::wrap(word, font::barlow_l, 100)) {
    CHECK(text::width(word.substr(l.start, l.length), font::barlow_l) <= 100);
    joined += word.substr(l.start, l.length);
  }
  CHECK_EQ(joined, word);
}
TEST(fit_shortens_with_dots) {
  CHECK_EQ(text::fit("Short", font::barlow_l, 200), std::string("Short"));
  const std::string s = text::fit("A very long title that cannot fit", font::barlow_l, 100);
  CHECK(s.size() > 3 && s.substr(s.size() - 3) == "...");
  CHECK(text::width(s, font::barlow_l) <= 100);
}
TEST(damaged_text_never_reads_past_the_end) {
  const std::string bad[] = {"\xC3", "\xE2\x82", "\xF0\x9F\x98", "\xFF\xFE", "a\xC3(b", "\xED\xA0\x80", std::string("\0\x01", 2)};
  for (const std::string& s : bad) { size_t at = 0; while (at < s.size()) text::next(s, at); CHECK_EQ(at, s.size()); lines(s, 1); text::fit(s, font::barlow_l, 5); }
}
TEST(clip_keeps_whole_characters) {
  CHECK_EQ(std::string(text::clip("a\xC3\xA4", 2)), std::string("a"));
  CHECK_EQ(std::string(text::clip("a\xC3\xA4", 3)), std::string("a\xC3\xA4"));
}
TEST(upper_handles_german) { CHECK_EQ(text::upper("Über größe"), std::string("ÜBER GRÖSSE")); }
TEST(every_face_has_the_german_and_basic_set) {
  using namespace font;
  for (const Face* f : {&barlow_l, &barlow_m, &mono_l, &mono_m, &jetbrains_l, &jetbrains_m, &atkinson_l, &atkinson_m, &title_l, &title_m, &numeral, &label}) {
    for (uint32_t c = 0x20; c < 0x7F; c++) CHECK(f->find(c) != nullptr);
    for (uint32_t c : {0xC4u, 0xD6u, 0xDCu, 0xE4u, 0xF6u, 0xFCu, 0xDFu, 0x2013u, 0x2019u}) CHECK(f->find(c) != nullptr);
    for (int i = 1; i < f->count; i++) CHECK(f->glyphs[i - 1].code < f->glyphs[i].code);
  }
}
TEST(every_text_face_shows_japanese) {
  using namespace font;
  const std::string all = "灯台の扉を緑に塗り直して、みんなを港に招待する。「議論」曜日・電話ガーデン々〇ー！？ＡΩЖ→";
  for (const Face* f : {&barlow_l, &barlow_m, &mono_l, &mono_m, &jetbrains_l, &jetbrains_m, &atkinson_l, &atkinson_m, &title_l, &title_m, &strong, &label})
    for (size_t at = 0; at < all.size();) {
      const Glyph* g = text::glyph(*f, text::next(all, at));
      CHECK(g != nullptr && g != f->find(0xA4) && g->w > 0 && !f->owns(g));
    }
  for (const Face* f : {&japanese_l, &japanese_m})
    for (int i = 1; i < f->count; i++) CHECK(f->glyphs[i - 1].code < f->glyphs[i].code);
  CHECK(text::glyph(barlow_l, 'a') == barlow_l.find('a'));
  CHECK(text::glyph(barlow_l, 0x1F600) == barlow_l.find(0xA4));       // what no table has keeps the stand-in sign
}
TEST(japanese_lines_break_without_spaces_and_keep_the_rules) {
  const std::string s = "灯台の扉を緑に塗り直して、みんなを「港」に招待する。ちょっと待って！次はGarden wallの話です。";
  const std::string noStart = "、。」！っょー", noEnd = "「";
  for (int w = 60; w <= 170; w++) {
    std::string joined;
    for (const auto l : text::wrap(s, font::barlow_l, w)) {
      const std::string line = s.substr(l.start, l.length);
      CHECK(text::width(line, font::barlow_l) <= w && line.size() >= 3);
      if (l.start) CHECK(noStart.find(line.substr(0, 3)) == std::string::npos || line[0] < 0x7F);
      if (l.start + l.length < s.size()) CHECK(line.substr(line.size() - 3) != noEnd);
      joined += line;
    }
    std::string whole = s, got = joined;
    std::erase(whole, ' '), std::erase(got, ' ');
    CHECK_EQ(got, whole);                              // nothing is lost
  }
}
TEST(large_titles_show_japanese_twice_as_large) {
  const font::Face& f = font::numeral;
  const std::string s = "庭";
  size_t at = 0;
  const font::Glyph* g = text::glyph(f, text::next(s, at));
  CHECK(g && !f.owns(g));
  CHECK_EQ(f.scale(g), 2);
  CHECK_EQ(text::width(s, f), 2 * int(g->advance));
  CHECK_EQ(f.scale(f.find('H')), 1);
  gfx::Canvas k;
  k.text(20, 100, s, f, gfx::Ink::Black);
  int top = 200, bottom = 0;
  for (int y = 0; y < 200; y++) for (int x = 0; x < 200; x++) if (k.black(x, y)) top = std::min(top, y), bottom = std::max(bottom, y);
  CHECK(bottom - top + 1 >= f.cap);                    // not smaller than the Latin capitals beside it
}
TEST(a_split_word_is_found_but_japanese_may_part) {
  const auto split = [](std::string_view s, int w) { return text::splitsWord(s, text::wrap(s, font::title_l, w)); };
  CHECK(!split("Lighthouse door", 160));
  CHECK(split("Donaudampfschifffahrtsgesellschaft", 160));
  CHECK(!split("庭の壁と新しいベンチの計画", 100));
  CHECK(!split("", 100));
}
TEST(language_signs_are_short_and_known) {
  CHECK_EQ(ui::languageSign("ja"), std::string("JP"));
  CHECK_EQ(ui::languageSign("fr"), std::string("FR"));
  CHECK_EQ(ui::languageSign("uk"), std::string("UA"));
  CHECK_EQ(ui::languageSign("yue"), std::string("YUE"));
}
TEST(rotation_moves_corners) {
  gfx::Canvas a, b;
  a.set(3, 0, true);
  gfx::rotate(a, gfx::Turn::Half, b);
  CHECK(b.black(196, 199));
  gfx::rotate(a, gfx::Turn::Quarter, b);
  CHECK(b.black(199, 3));
}

// A light value must still be read, not only be there: 80 % became 60 % when every second pixel of a thin letter was left
// out. The strokes in which two similar characters differ must survive, wherever the text begins.
TEST(REQ_VIS_2_light_text_keeps_similar_characters_apart) {
  for (const font::Face* f : {&font::barlow_m, &font::mono_m, &font::jetbrains_m, &font::atkinson_m})
    for (int phase = 0; phase < 4; phase++) {
      const auto draw = [&](char c, gfx::Ink ink) { gfx::Canvas k; k.text(4 + phase % 2, 30 + phase / 2, std::string(1, c), *f, ink); return k; };
      const auto apart = [](const gfx::Canvas& a, const gfx::Canvas& b) {
        int n = 0;
        for (int y = 0; y < 60; y++) for (int x = 0; x < 60; x++) n += a.black(x, y) != b.black(x, y);
        return n;
      };
      const std::string similar = "0368925BDORPEF";
      for (char a : similar) for (char b : similar) {
        if (a >= b) continue;
        const int whole = apart(draw(a, gfx::Ink::Black), draw(b, gfx::Ink::Black)), light = apart(draw(a, gfx::Ink::LightBlack), draw(b, gfx::Ink::LightBlack));
        if (whole < 5) continue;                     // 0, O and D: the fonts themselves hardly tell them apart, in black too
        if (light < 2 || light * 2 < whole) std::printf("  size %d cap %d phase %d: %c and %c differ in %d of %d\n", f->size, f->cap, phase, a, b, light, whole);
        CHECK(light >= 2 && light * 2 >= whole);
      }
    }
}
