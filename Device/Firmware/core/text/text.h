// UTF-8, measuring, shortening and wrapping. Never fails: damaged text is skipped, not refused.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/font/font.h"

namespace text {

// Reads one character and moves `at` past it. A damaged byte gives U+FFFD and moves by one.
uint32_t next(std::string_view s, size_t& at);
void append(std::string& out, uint32_t code);
// The glyph to draw, a close replacement, or a small box. Null for marks and controls that take no room.
const font::Glyph* glyph(const font::Face& f, uint32_t code);
int width(std::string_view s, const font::Face& f);
// Whole text if it fits, otherwise shortened with "...".
std::string fit(std::string_view s, const font::Face& f, int max);
std::string upper(std::string_view s);
// At most `bytes`, never cutting a character.
std::string_view clip(std::string_view s, size_t bytes);

struct Line {
  uint32_t start, length;  // bytes in the source
};
// Wraps at words, and between Japanese characters; keeps line breaks; splits a word that is longer than a line.
// `from` allows a page to be laid out without the pages before it. Stops after `limit` lines.
std::vector<Line> wrap(std::string_view s, const font::Face& f, int max, size_t from = 0, size_t limit = SIZE_MAX);

// Whether a line ends inside a word, because the word is longer than a line.
bool splitsWord(std::string_view s, const std::vector<Line>& lines);

}  // namespace text
