// Where things go. The numbers come from the captures (Large, no margin) and scale with the capital height.
// With side navigation the margin is the same on all four sides (D-43): rows and lines share the height that is left, so
// that the last one ends as close to the edge as the first one begins. Top navigation has its position line down there.
#pragma once
#include <algorithm>

#include "core/ui/screens.h"

namespace ui {

inline constexpr int kStatusSize = 19, kStatusPitch = 21;
inline bool wirelessConnected(const Status& s) { return s.wifi || s.bluetooth; }
inline bool showOfflineLeaf(const Status& s) { return !s.computer && !wirelessConnected(s); }

struct Metrics {
  const font::Face* body;
  const font::Face* title;
  int cap;
  bool top, large;
  int column;          // x of the hint column, side navigation only
  int x0, x1;          // boxes
  int text, textEnd;   // text inside boxes
  int read, readEnd;   // text without a box
  int y0, y1;          // content, both ends usable
  int pitch() const {                                      // menu rows: 23, or up to 25 to fill the page
    const int least = cap + 9;
    return top ? least : (y1 - y0) / ((y1 - y0) / least);
  }
  int row() const { return pitch() - 1; }                  // menu box
  int inRow(int height) const { return (height + cap + 2) / 2; }  // baseline inside a box
  int first() const { return y0 + 5 + cap; }               // first and last baseline of a page of text, side navigation;
  int last() const { return std::min(195, y1 - 3); }       // below it stay the tails of g and p
  int reading() const {                                    // 23, or 24 and more to fill the page
    if (top) return cap + 9;
    const int span = last() - first();
    return span / (span / (cap + 10));
  }
  int connectionLeft() const { return x1 - kStatusSize - 2; }  // Top navigation
  int statusLeft(const Status& s) const {
    return connectionLeft() - (s.computer && wirelessConnected(s) ? kStatusPitch : 0);
  }
  int lower() const { return top ? 0 : y1 - 190; }         // how much further down than in the captures the page ends
};

inline Metrics metrics(const model::Settings& s) {
  static const font::Face* const large[] = {&font::barlow_l, &font::mono_l, &font::jetbrains_l, &font::atkinson_l};
  static const font::Face* const medium[] = {&font::barlow_m, &font::mono_m, &font::jetbrains_m, &font::atkinson_m};
  Metrics m;
  m.large = s.size == model::Size::Large;
  m.body = (m.large ? large : medium)[int(s.face)];
  m.title = m.large ? &font::title_l : &font::title_m;
  m.cap = m.body->cap;
  m.top = s.navigation == model::Navigation::Top;
  // The margin moves text away from the edge of the glass. Boxes reach 6 pixels further out than their text.
  static const int margins[] = {14, 7, 0}, columns[] = {5, 2, 0};
  const int margin = margins[int(s.margin)], shift = columns[int(s.margin)];
  const int box = margin > 6 ? margin - 6 : 0;
  m.x0 = box, m.x1 = 200 - box;
  m.read = margin, m.readEnd = 200 - (margin > 1 ? margin : 1);
  m.column = 0;
  if (s.navigation == model::Navigation::Left) m.column = shift, m.x0 = shift + 29, m.read = shift + 28;
  if (s.navigation == model::Navigation::Right) m.column = 179 - shift, m.x1 = m.column - 8, m.readEnd = m.column - 8;
  m.text = m.x0 + 5;
  m.textEnd = m.x1 - (margin ? 5 : 7);
  m.y0 = m.top ? 24 : shift;
  m.y1 = m.top ? 194 : 200 - shift;
  return m;
}

inline gfx::Ink light(bool white) { return white ? gfx::Ink::LightWhite : gfx::Ink::LightBlack; }
inline gfx::Ink solid(bool white) { return white ? gfx::Ink::White : gfx::Ink::Black; }

void right(gfx::Canvas& c, int end, int baseline, std::string_view s, const font::Face& f, gfx::Ink ink);
void centered(gfx::Canvas& c, int x0, int x1, int baseline, std::string_view s, const font::Face& f, gfx::Ink ink);
// The crayon waveform uses the same recording and seed at every size (sketch.cpp).
void sketch(gfx::Canvas& c, gfx::Rect r, const uint8_t (&wave)[model::kWaveBars], uint32_t number, bool on);
uint32_t mix(uint32_t v);                                  // spreads a number, so that neighbours look unrelated (sleep.cpp)
// `full`: the content uses the rest of the header itself.
void drawChrome(gfx::Canvas& c, const Context& ctx, const Metrics& m, const Chrome& chrome, bool full = false);
void drawNotice(gfx::Canvas& c, const Context& ctx, const Metrics& m, const Chrome& chrome);
void graph(gfx::Canvas& c, int x0, int x1, int full, int empty, const std::vector<Point>& p, int64_t begin, int64_t end);
// Drawings keep 6 pixels free at the edge of the glass, as in the captures.
inline gfx::Rect inside(gfx::Rect r) {
  const int x = std::max(r.x, 6), y = std::max(r.y, 6);
  return {x, y, std::min(r.right(), 194) - x, std::min(r.bottom(), 194) - y};
}
// Text in Barlow, wrapped; returns the baseline after the last line.
int paragraph(gfx::Canvas& c, int x, int end, int baseline, int step, int last, std::string_view s, const font::Face& f,
              bool middle = false, gfx::Ink ink = gfx::Ink::Black);
// In a string, this byte stands for the Switch button. It is drawn as a small tall pill, the shape of the button's hint.
constexpr char kSwitch = '\x01';
int switchWidth(std::string_view s, const font::Face& f);
// The face for a hint with the pill: the page's own, or Barlow Medium where that is too wide for one line.
const font::Face& hintFace(std::string_view s, const font::Face& f, int room);
// One line with the pill in place of kSwitch; returns where it ends.
int switchText(gfx::Canvas& c, int x, int baseline, std::string_view s, const font::Face& f, gfx::Ink ink);

}  // namespace ui
