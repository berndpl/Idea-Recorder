#include "core/gfx/canvas.h"

#include <cstdlib>

#include "core/text/text.h"

namespace gfx {

static bool pattern(Fill f, int x, int y) {
  switch (f) {
    case Fill::Black: return true;
    case Fill::White: return false;
    case Fill::Plate: return !(y & 1) && (x & 3) == (y & 3);
    case Fill::Grey: return ((x + y) & 1) != 0;
    case Fill::Lines: return y % 3 == 0;
    case Fill::Diagonal: return (x + y) % 3 == 0;
  }
  return false;
}

void Canvas::fill(Rect r, Fill f) {
  for (int y = r.y; y < r.bottom(); y++)
    for (int x = r.x; x < r.right(); x++) set(x, y, pattern(f, x, y));
}

// Rows of a rounded corner, from the edge inwards.
static int inset(Corner c, int edge) {
  static const uint8_t small[] = {4, 2, 1, 1}, medium[] = {5, 2, 1, 1, 1}, hint[] = {4, 2, 1, 1},
                       round[] = {7, 5, 4, 3, 2, 1, 1};
  switch (c) {
    case Corner::Small: return edge < 4 ? small[edge] : 0;
    case Corner::Medium: return edge < 5 ? medium[edge] : 0;
    case Corner::Hint: return edge < 4 ? hint[edge] : 0;
    case Corner::Round: return edge < 7 ? round[edge] : 0;
  }
  return 0;
}

void Canvas::box(Rect r, Fill f, Corner c) {
  for (int y = 0; y < r.h; y++) {
    const int in = inset(c, y < r.h - 1 - y ? y : r.h - 1 - y);
    for (int x = in; x < r.w - in; x++) set(r.x + x, r.y + y, pattern(f, x, y));
  }
}

void Canvas::frame(Rect r, Corner c) {
  for (int y = 0; y < r.h; y++) {
    const int edge = y < r.h - 1 - y ? y : r.h - 1 - y;
    const int in = inset(c, edge), before = edge ? inset(c, edge - 1) : r.w;
    for (int x = in; x < r.w - in; x++) {
      const int side = x < r.w - 1 - x ? x : r.w - 1 - x;
      set(r.x + x, r.y + y, edge == 0 || side == in || side < before);
    }
  }
}

void Canvas::outline(Rect r) {
  for (int x = r.x; x < r.right(); x++) set(x, r.y, true), set(x, r.bottom() - 1, true);
  for (int y = r.y; y < r.bottom(); y++) set(r.x, y, true), set(r.right() - 1, y, true);
}

void Canvas::line(int x0, int y0, int x1, int y1, Ink c, int width) {
  const int dx = std::abs(x1 - x0), dy = -std::abs(y1 - y0);
  const int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  for (;;) {
    for (int a = 0; a < width; a++)
      for (int b = 0; b < width; b++) ink(x0 + a - (width - 1) / 2, y0 + b - (width - 1) / 2, c);
    if (x0 == x1 && y0 == y1) return;
    const int e2 = 2 * err;
    if (e2 >= dy) err += dy, x0 += sx;
    if (e2 <= dx) err += dx, y0 += sy;
  }
}

void Canvas::hline(int x0, int x1, int y, int step, int on) {
  for (int x = x0; x < x1; x++)
    if ((x - x0) % step < on) set(x, y, true);
}

void Canvas::art(int x, int y, const char* const* rows, int count, bool invert) {
  for (int r = 0; r < count; r++)
    for (int i = 0; rows[r][i]; i++) {
      if (rows[r][i] == '#') set(x + i, y + r, !invert);
      if (rows[r][i] == 'o') set(x + i, y + r, invert);
    }
}

Canvas::Observer Canvas::observer = nullptr;
int Canvas::text(int x, int baseline, std::string_view s, const font::Face& f, Ink c) {
  const int from = x;
  // In the Medium sizes every second pixel would break the thin strokes: 80 % read as 60 %, and with a plain pattern of
  // three in four as 00 %. So the pattern only thins what has a neighbour above or below, and horizontal strokes stay whole.
  // Japanese characters have thin strokes in every size.
  const bool light = c == Ink::LightBlack || c == Ink::LightWhite;
  for (size_t at = 0; at < s.size();) {
    const uint32_t code = text::next(s, at);
    const font::Glyph* g = text::glyph(f, code);
    if (!g) continue;
    const bool soft = light && (f.cap < 12 || !f.owns(g));
    const Ink shade = !soft ? c : c == Ink::LightBlack ? Ink::Black : Ink::White;
    const int stride = (g->w + 7) / 8;
    const uint8_t* bits = f.pixels(g);
    const auto dot = [&](int row, int col) { return row >= 0 && row < g->h && col >= 0 && col < g->w && (bits[row * stride + (col >> 3)] >> (7 - (col & 7)) & 1); };
    const int times = f.scale(g);
    // Twice as large: a corner takes the value of its two neighbours if they agree, so that slanted strokes have no steps
    // (the rule known as EPX or Scale2x).
    const auto on = [&](int row, int col) {
      if (times == 1) return dot(row, col);
      if (row < 0 || col < 0) return false;
      const int y = row / 2, x2 = col / 2, up = row % 2 ? 1 : -1, side = col % 2 ? 1 : -1;
      const bool a = dot(y + up, x2), b = dot(y, x2 + side);
      return a == b && a != dot(y - up, x2) && b != dot(y, x2 - side) ? a : dot(y, x2);
    };
    for (int row = 0; row < g->h * times; row++)
      for (int col = 0; col < g->w * times; col++) {
        if (!on(row, col)) continue;
        const int px = x + g->dx * times + col, py = baseline + g->dy * times + row;
        if (soft && !((px | py) & 1) && (on(row - 1, col) || on(row + 1, col))) continue;
        ink(px, py, shade);
      }
    x += f.advance(g);
  }
  if (observer) observer(from, baseline, x, s, f);
  return x;
}

void Canvas::halo(int x, int baseline, std::string_view s, const font::Face& f, int radius) {
  for (int dy = -radius; dy <= radius; dy++)
    for (int dx = -radius; dx <= radius; dx++) text(x + dx, baseline + dy, s, f, Ink::White);
}

void rotate(const Canvas& from, Turn turn, Canvas& to) {
  if (turn == Turn::None) {
    to = from;
    return;
  }
  for (int y = 0; y < kSize; y++)
    for (int x = 0; x < kSize; x++) {
      if (turn == Turn::Half) to.set(kSize - 1 - x, kSize - 1 - y, from.black(x, y));
      else to.set(kSize - 1 - y, x, from.black(x, y));
    }
}

}  // namespace gfx
