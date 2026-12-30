// The 200 x 200 one-bit picture and the few drawing operations the interface needs.
#pragma once
#include <cstdint>
#include <cstring>
#include <string_view>

#include "core/font/font.h"

namespace gfx {

constexpr int kSize = 200;
constexpr int kStride = kSize / 8;
constexpr int kBytes = kStride * kSize;

struct Rect {
  int x, y, w, h;
  int right() const { return x + w; }
  int bottom() const { return y + h; }
};

// Light keeps every second pixel, so secondary text has the same size but less weight.
enum class Ink : uint8_t { Black, White, LightBlack, LightWhite };
// Plate marks the unfocused Record cell: one pixel in eight.
enum class Fill : uint8_t { Black, White, Plate, Grey, Lines, Diagonal };
enum class Corner : uint8_t { Small, Medium, Hint, Round };  // menu rows, note rows, header hints, column hints

class Canvas {
 public:
  Canvas() { clear(); }
  void clear() { std::memset(bits_, 0xFF, kBytes); }
  bool black(int x, int y) const {
    return inside(x, y) && !(bits_[y * kStride + (x >> 3)] >> (7 - (x & 7)) & 1);
  }
  void set(int x, int y, bool isBlack) {
    if (!inside(x, y)) return;
    const uint8_t mask = uint8_t(0x80 >> (x & 7));
    uint8_t& b = bits_[y * kStride + (x >> 3)];
    b = isBlack ? uint8_t(b & ~mask) : uint8_t(b | mask);
  }
  void ink(int x, int y, Ink c) {
    if ((c == Ink::LightBlack || c == Ink::LightWhite) && !((x + y) & 1)) return;
    set(x, y, c == Ink::Black || c == Ink::LightBlack);
  }
  void fill(Rect r, Fill f);
  void box(Rect r, Fill f, Corner c);  // rounded; patterns start at the box
  void frame(Rect r, Corner c);        // one pixel, rounded, white inside
  void outline(Rect r);                // one pixel, square corners
  void line(int x0, int y0, int x1, int y1, Ink c, int width = 1);
  void hline(int x0, int x1, int y, int step = 1, int on = 1);
  // Rows of text pictures: '#' black, 'o' white, anything else untouched.
  void art(int x, int y, const char* const* rows, int count, bool invert = false);
  // Draws on a baseline and returns the pen position after the text.
  int text(int x, int baseline, std::string_view utf8, const font::Face& f, Ink c);
  // For layout tests: told about every text and where it ends.
  using Observer = void (*)(int x, int baseline, int end, std::string_view text, const font::Face& f);
  static Observer observer;
  void halo(int x, int baseline, std::string_view utf8, const font::Face& f, int radius);

  const uint8_t* data() const { return bits_; }
  uint8_t* data() { return bits_; }
  bool operator==(const Canvas& o) const { return !std::memcmp(bits_, o.bits_, kBytes); }

 private:
  static bool inside(int x, int y) { return unsigned(x) < unsigned(kSize) && unsigned(y) < unsigned(kSize); }
  uint8_t bits_[kBytes];               // 1 is white, leftmost pixel in the highest bit
};

enum class Turn : uint8_t { None, Quarter, Half };
// The interface is always drawn upright; the panel gets it turned.
void rotate(const Canvas& from, Turn turn, Canvas& to);

}  // namespace gfx
