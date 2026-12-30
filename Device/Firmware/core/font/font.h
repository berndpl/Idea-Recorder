// One-bit glyph tables. Baked in advance, so that every board draws the same pixels.
#pragma once
#include <cstdint>

namespace font {

struct Glyph {
  uint32_t offset;   // first byte in the bitmap; rows are padded to whole bytes
  uint16_t code;     // Unicode, ascending in the table
  uint8_t w, h;
  int8_t dx, dy;     // from the pen on the baseline to the top left pixel
  uint8_t advance;
};

struct Face {
  const uint8_t* bits;
  const Glyph* glyphs;
  uint16_t count;
  uint8_t size;
  uint8_t cap;       // height of a capital letter
  const Face* more;  // where to look for what this one lacks: Japanese, Greek and Cyrillic letters, signs
  uint8_t times;     // how much larger those are drawn, 1 or 2: a table of large Kanji would not fit into the image
  const Glyph* find(uint32_t code) const;
  bool owns(const Glyph* g) const { return g >= glyphs && g < glyphs + count; }
  int scale(const Glyph* g) const { return owns(g) ? 1 : times; }
  int advance(const Glyph* g) const { return g->advance * scale(g); }
  const uint8_t* pixels(const Glyph* g) const { return (owns(g) || !more ? bits : more->bits) + g->offset; }
};

extern const Face barlow_l, barlow_m, mono_l, mono_m, jetbrains_l, jetbrains_m, atkinson_l, atkinson_m;
extern const Face japanese_l, japanese_m;
extern const Face title_l, title_m, strong, numeral, label;

}  // namespace font
