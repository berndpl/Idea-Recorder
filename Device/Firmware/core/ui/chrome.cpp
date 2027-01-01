// The parts around the content: button hints, status symbols, page marks, notices.
#include <string_view>

#include "core/ui/metrics.h"

namespace ui {

using gfx::Canvas;
using gfx::Corner;
using gfx::Fill;
using gfx::Ink;
using gfx::Rect;

namespace {

struct Art { int w, h; const char* const* rows; };
// The build stops if a row is not as wide as stated: a symbol placed by a wrong width sits beside the middle.
template <size_t N>
constexpr bool wide(const char* const (&rows)[N], size_t w) {
  for (const char* row : rows)
    if (std::string_view(row).size() != w) return false;
  return true;
}
#define ART(name, w, ...) \
  constexpr const char* name##Rows[] = {__VA_ARGS__}; \
  static_assert(wide(name##Rows, w), #name " has a row of another width"); \
  constexpr Art name{w, int(sizeof(name##Rows) / sizeof(*name##Rows)), name##Rows}

// Select symbols: white on black. '#' is the drawn pixel; drawn inverted.
ART(back, 7, "....###", "...###.", "..###..", ".###...", "###....", ".###...", "..###..", "...###.", "....###");
ART(next, 7, "###....", ".###...", "..###..", "...###.", "....###", "...###.", "..###..", ".###...", "###....");
ART(record, 9, "....#....", "..#####..", ".#######.", ".#######.", "#########", ".#######.", ".#######.", "..#####..",
    "....#....");
ART(eye, 15, ".....#####.....", "...#########...", "..#####.#####..", ".#####...#####.", "#####.....#####",
    ".#####...#####.", "..#####.#####..", "...#########...", ".....#####.....");
ART(play, 9, "#........", "###......", "#####....", "#######..", "#########", "#######..", "#####....", "###......",
    "#........");
ART(stop, 9, "#########", "#########", "#########", "#########", "#########", "#########", "#########", "#########",
    "#########");
ART(finish, 11, ".#.......#.", "###.....###", ".###...###.", "..###.###..", "...#####...", "....###....", "...#####...",
    "..###.###..", ".###...###.", "###.....###", ".#.......#.");
ART(change, 13, "....#...#....", "...##...##...", "..###...###..", ".###.....###.", "###.......###", ".###.....###.",
    "..###...###..", "...##...##...", "....#...#....");
ART(undo, 13, "...##........", "..##.........", ".#########...", "##########...", ".#########.#.", "..##.....###.",
    "...##.....##.", "..........##.", ".........###.", "....#######..", "....######...");
ART(explain, 5, ".###.", ".###.", ".....", "####.", "####.", ".###.", ".###.", ".###.", ".###.", "#####", "#####");
// Switch symbols: black on white.
ART(down, 13, "###.......###", ".###.....###.", "..###...###..", "...###.###...", "....#####....", ".....###.....");
ART(first, 13, ".....###.....", "....#####....", "...###.###...", "..###...###..", ".###.....###.", ".....###.....",
    "....#####....", "...###.###...", "..###...###..", ".###.....###.");
ART(menu, 13, "###..###..###", "###..###..###", "###..###..###");
ART(confirm, 11, ".........#.", "........###", ".......###.", "......###..", ".#...###...", "###.###....",
    ".#####.....", "..###......", "...#.......");
ART(moment, 11, ".#####.....", ".#######...", ".#########.", ".##########", ".#########.", ".#######...",
    ".#####.....", ".##........", ".##........", ".##........", ".##........");
ART(other, 17, "......###.###....", ".....###...###...", "....###.....###..", "...###.......###.", "..###.........###",
    "...###.......###.", "....###.....###..", ".....###...###...", "......###.###....");
ART(volume, 13, "....##.......", "...###...#...", "..####....#..", "######.#..#..", "######..#.#..", "######..#.#..",
    "######.#..#..", "..####....#..", "...###...#...", "....##.......");
// Status symbols in the column, 17 wide with their own inset.
ART(sync, 14, "..##....##....", ".####...##....", "######..##....", "..##....##....", "..##....##....", "..##....##....",
    "..##....##....", "..##....##....", "..##....##....", "..##..######..", "..##...####...", "..##....##....");
ART(wifiSmall, 9, "..#####..", ".#.....#.", "#.......#", "...###...", "..#...#..", ".........", "....#....");
ART(wifiLarge, 17, ".....#######.....", "...##.......##...", "..#...........#..", ".#...#######...#.",
    "#...#.......#...#", "...#.........#...", "......#####......", ".....#.....#.....",
    "....#.......#....", ".................", "........#........");
ART(offlineLeaf, 13, "...........##", ".........##.#", "......###...#", "....##......#", "...#........#",
    "..#......#..#", "..#.....#...#", ".#.....#...#.", ".#....#....#.", ".#...#....#..",
    "..#.#....#...", "..###..##....", "..#..##......", ".#...........", "#............");
ART(charging, 7, "..###..", ".#####.", "#######", "#######", "#######", ".#####.", "..###..");
// Smaller ones for the header.
ART(syncTop, 9, "..#...#..", ".###..#..", "#.#.#.#..", "..#...#..", "..#...#..", "..#...#..", "..#.#.#.#", "..#..###.",
    "..#...#..");
ART(chargingTop, 5, ".###.", "#####", "#####", "#####", ".###.");
// Page marks.
ART(markFull, 5, "..#..", ".###.", "#####", ".###.", "..#..");
ART(markOpen, 5, "..#..", ".#.#.", "#...#", ".#.#.", "..#..");
ART(markSmall, 5, ".....", "..#..", ".#.#.", "..#..", ".....");
#undef ART

void put(Canvas& c, const Art& a, int x, int y, bool white = false) { c.art(x, y, a.rows, a.h, white); }
void middle(Canvas& c, const Art& a, Rect r, bool white) {
  put(c, a, r.x + (r.w - a.w) / 2, r.y + (r.h - a.h) / 2, white);
}

const Art* symbol(Select s) {
  switch (s) {
    case Select::Back: return &back;
    case Select::Open: return &eye;
    case Select::Play: return &play;
    case Select::Stop: return &stop;
    case Select::Record: return &record;
    case Select::Next: return &next;
    case Select::Finish: return &finish;
    case Select::Change: return &change;
    case Select::Undo: return &undo;
    case Select::Explain: return &explain;
    case Select::None: break;
  }
  return nullptr;
}
const Art* symbol(Switch s) {
  switch (s) {
    case Switch::Next: return &down;
    case Switch::First: return &first;
    case Switch::Menu: return &menu;
    case Switch::Other: return &other;
    case Switch::Volume: return &volume;
    case Switch::Moment: return &moment;
    case Switch::Confirm: return &confirm;
    case Switch::None: break;
  }
  return nullptr;
}

// Battery level, filled clockwise from the top.
void ring(Canvas& c, int cx, int cy, int radius, int percent) {
  const int outer = (radius * 2 + 1) * (radius * 2 + 1), inner = (radius * 2 - 5) * (radius * 2 - 5);
  const int thin = (radius * 2 - 1) * (radius * 2 - 1);
  const int angle = percent * 360 / 100, ex = isin(angle), ey = -icos(angle);
  for (int y = -radius; y <= radius; y++)
    for (int x = -radius; x <= radius; x++) {
      const int d = 4 * (x * x + y * y);
      if (d > outer) continue;
      const bool rightHalf = x > 0 || (x == 0 && y < 0);
      const int side = ex * y - ey * x;       // below zero: before the end of the arc
      const bool filled = percent >= 100 || (percent > 0 && (angle <= 180 ? rightHalf && side <= 0
                                                                          : rightHalf || side <= 0));
      if (filled ? d > inner : d > thin) c.set(cx + x, cy + y, true);
    }
}

void bluetooth(Canvas& c, Rect r, int scale) {
  const int x = r.x + r.w / 2, y = r.y + r.h / 2;
  const int dx = 3 * scale, dy = 2 * scale;
  c.line(x, y - 2 * dy, x, y + 2 * dy, Ink::Black);
  c.line(x, y - 2 * dy, x + dx, y - dy, Ink::Black);
  c.line(x + dx, y - dy, x - dx, y + dy, Ink::Black);
  c.line(x, y + 2 * dy, x + dx, y + dy, Ink::Black);
  c.line(x + dx, y + dy, x - dx, y - dy, Ink::Black);
}

void wireless(Canvas& c, Rect r, const Status& s) {
  if (s.wifi && s.bluetooth) {
    middle(c, wifiSmall, {r.x, r.y, 9, r.h}, false);
    bluetooth(c, {r.right() - 9, r.y, 9, r.h}, 1);
  } else if (s.wifi) {
    middle(c, wifiLarge, r, false);
  } else if (s.bluetooth) {
    bluetooth(c, r, 2);
  }
}

void computer(Canvas& c, Rect r) {
  c.fill({r.x + 3, r.y + 4, 13, 9}, Fill::Black);
  c.fill({r.x + 1, r.y + 14, r.w - 2, 2}, Fill::Black);
}

void column(Canvas& c, const Context& ctx, const Metrics& m, const Chrome& chrome) {
  const int x = m.column, hintTop = m.y0;
  // The hints keep the order of the physical buttons: the tall one is the upper button. Turned by 180 degrees
  // the round lower button is on top.
  if (const Art* a = symbol(chrome.select)) {
    const Rect r{x, hintTop, 21, 21};
    c.box(r, Fill::Black, Corner::Round);
    int dx = 0;
    if (chrome.select == Select::Play) dx = 1;
    if (chrome.select == Select::Next) dx = 1;
    if (chrome.select == Select::Back) dx = -1;
    middle(c, *a, {r.x + dx, r.y, r.w, r.h}, true);
  }
  if (const Art* a = symbol(chrome.other)) {
    const Rect r{x, hintTop + 23, 21, 45};
    c.frame(r, Corner::Round);
    middle(c, *a, r, false);
  }
  const Status& s = ctx.status;
  const int connectionTop = m.y1 - kStatusSize - 2;
  const int connectionLeft = x + (21 - kStatusSize) / 2;
  if (s.computer) computer(c, {connectionLeft, connectionTop, kStatusSize, kStatusSize});
  int statusTop = connectionTop;
  if (wirelessConnected(s) || showOfflineLeaf(s)) {
    if (s.computer) statusTop -= kStatusPitch;
    const Rect slot{connectionLeft, statusTop, kStatusSize, kStatusSize};
    if (showOfflineLeaf(s)) middle(c, offlineLeaf, slot, false);
    else wireless(c, slot, s);
  }
  int bottom = statusTop - 5;
  auto slot = [&](const Art& a, bool on, int size) {
    if (!on || bottom - a.h + 1 < hintTop + 69) return;
    put(c, a, x + 10 - a.w / 2, bottom - a.h + 1);
    bottom -= size;
  };
  if (ctx.settings.ring) ring(c, x + 10, bottom - 7, 7, s.battery), bottom -= 22;
  slot(charging, s.charging && !s.computer, 15);
  slot(sync, s.sync, 19);
  // Page marks sit directly above the symbols, as many as there is room for.
  const int lowest = bottom - 2, room = (lowest - 71 - hintTop) / 8;
  int count = chrome.pages < 5 ? chrome.pages : 5;
  if (count > room) count = room;
  if (chrome.pages < 2 || count < 2 || (count < 3 && chrome.pages > 2)) return;
  int from = chrome.page - count / 2;
  if (from > chrome.pages - count) from = chrome.pages - count;
  if (from < 0) from = 0;
  for (int i = 0; i < count; i++) {
    const int page = from + i;
    const bool fades = (i == 0 && from > 0) || (i == count - 1 && from + count < chrome.pages);
    put(c, page == chrome.page ? markFull : fades ? markSmall : markOpen, x + 8, lowest - (count - 1 - i) * 8 - 2);
  }
}

void header(Canvas& c, const Context& ctx, const Metrics& m, const Chrome& chrome, bool full) {
  const int x = m.x0;
  if (const Art* a = symbol(chrome.select)) {
    const Rect r{x, 1, 22, 19};
    c.box(r, Fill::Black, Corner::Hint);
    middle(c, *a, r, true);
  }
  if (const Art* a = symbol(chrome.other)) {
    const Rect r{x + 28, 1, 22, 19};
    c.frame(r, Corner::Hint);
    middle(c, *a, {r.x, r.y, r.w + 1, r.h + (a->h & 1 ? 0 : 1)}, false);
  }
  const Status& s = ctx.status;
  if (s.computer) computer(c, {m.connectionLeft(), 1, kStatusSize, kStatusSize});
  const Rect connection{m.statusLeft(s), 1, kStatusSize, kStatusSize};
  if (showOfflineLeaf(s)) middle(c, offlineLeaf, connection, false);
  else wireless(c, connection, s);
  if (full) return;
  // Status from the right. Words come first: a symbol that does not fit beside them is left out.
  const int words = x + (chrome.other == Switch::None ? 28 : 54);
  const int limit = chrome.title.empty() ? words : words + text::width(chrome.title, *m.body) + 6;
  int end = m.statusLeft(ctx.status) - 5, used = m.statusLeft(ctx.status) - 4;
  bool room = true;                                  // the first one that does not fit ends the row: the order never changes
  auto slot = [&](const Art& a, bool on) {
    if (!on || !(room = room && end - a.w >= limit)) return;
    put(c, a, end - a.w, 10 - a.h / 2);
    used = end - a.w - 4, end -= a.w + 8;
  };
  if (ctx.settings.ring && (room = end - 13 >= limit)) ring(c, end - 7, 10, 6, s.battery), used = end - 17, end -= 20;
  slot(syncTop, s.sync);
  slot(chargingTop, s.charging && !s.computer);
  if (!chrome.title.empty())
    c.text(words, 4 + m.cap, text::fit(chrome.title, *m.body, used - words), *m.body, Ink::Black);
}

}  // namespace

int isin(int d) {
  d %= 360;
  if (d < 0) d += 360;
  const bool negative = d > 180;
  if (negative) d -= 180;
  // Bhaskara's approximation, within 0.2 percent, without floating point.
  const int p = d * (180 - d), v = 4096 * p / (40500 - p);
  return negative ? -v : v;
}

void right(Canvas& c, int end, int baseline, std::string_view s, const font::Face& f, Ink ink) {
  c.text(end - text::width(s, f), baseline, s, f, ink);
}
void centered(Canvas& c, int x0, int x1, int baseline, std::string_view s, const font::Face& f, Ink ink) {
  c.text((x0 + x1 - text::width(s, f)) / 2, baseline, s, f, ink);
}

void drawChrome(Canvas& c, const Context& ctx, const Metrics& m, const Chrome& chrome, bool full) {
  if (!m.top) return column(c, ctx, m, chrome);
  header(c, ctx, m, chrome, full);
  if (chrome.pages > 1) {
    const int a = 200 * chrome.page / chrome.pages, b = 200 * (chrome.page + 1) / chrome.pages;
    c.hline(0, 200, 198, 4);
    c.fill({a, 197, b - a, 3}, Fill::Black);
  }
}

void drawNotice(Canvas& c, const Context& ctx, const Metrics& m, const Chrome& chrome) {
  if (chrome.notice.empty()) return;
  if (m.top) {
    // The hints stay: they still say what a press does.
    const int x = m.x0 + (chrome.other == Switch::None ? 26 : 54);
    const int left = chrome.select == Select::None ? m.x0 : x;
    const int height = m.large ? 21 : 19;
    const int width = m.statusLeft(ctx.status) - 4 - left;
    if (text::width(chrome.notice, *m.body) <= width - 12) {
      const Rect r{left, 1, width, height};
      c.fill(r, Fill::White);
      c.box(r, Fill::Black, Corner::Hint);
      c.text(r.x + 6, 3 + m.cap, chrome.notice, *m.body, Ink::White);
    } else {
      // A longer notice has room below the header, with the status symbols still visible.
      const Rect r{m.x0, m.y0, m.x1 - m.x0, height};
      c.fill(r, Fill::White);
      c.box(r, Fill::Black, Corner::Hint);
      c.text(r.x + 6, r.y + (r.h + m.cap) / 2, text::fit(chrome.notice, *m.body, r.w - 12), *m.body, Ink::White);
    }
  } else {
    const Rect r{m.x0, m.y0, m.x1 - m.x0, m.cap + (m.large ? 10 : 8)};
    c.fill({r.x, 0, r.w, r.bottom() + 3}, Fill::White);
    c.box(r, Fill::Black, Corner::Medium);
    c.text(m.text, r.y + (r.h + m.cap) / 2, text::fit(chrome.notice, *m.body, m.textEnd - m.text), *m.body, Ink::White);
  }
}

namespace {
int pillWidth(const font::Face& f) { return std::max(8, f.cap * 3 / 5 + 2); }
}  // namespace

int switchWidth(std::string_view s, const font::Face& f) {
  int w = 0;
  for (size_t at = 0;;) {
    const size_t mark = s.find(kSwitch, at);
    w += text::width(s.substr(at, mark - at), f);
    if (mark == std::string_view::npos) return w;
    w += pillWidth(f), at = mark + 1;
  }
}

const font::Face& hintFace(std::string_view s, const font::Face& f, int room) {
  return switchWidth(s, f) <= room ? f : font::barlow_m;
}

int switchText(Canvas& c, int x, int baseline, std::string_view s, const font::Face& f, Ink ink) {
  for (size_t at = 0;;) {
    const size_t mark = s.find(kSwitch, at);
    const std::string_view part = s.substr(at, mark - at);
    const size_t from = std::min(part.find_first_not_of(' '), part.size()), to = part.find_last_not_of(' ') + 1;
    if (from < to) c.text(x + text::width(part.substr(0, from), f), baseline, part.substr(from, to - from), f, ink);
    x += text::width(part, f);
    if (mark == std::string_view::npos) return x;
    // An outline with rounded ends, as tall as a capital and a little more. Solid even beside grey words: it is a button.
    const Ink pen = ink == Ink::LightBlack ? Ink::Black : ink == Ink::LightWhite ? Ink::White : ink;
    const int w = pillWidth(f) - 2, x1 = x + 1 + w - 1, top = baseline - f.cap - 1, bottom = baseline + 1;
    x += 1;
    c.line(x, top + 2, x, bottom - 2, pen), c.line(x1, top + 2, x1, bottom - 2, pen);
    c.line(x + 2, top, x1 - 2, top, pen), c.line(x + 2, bottom, x1 - 2, bottom, pen);
    c.line(x + 1, top + 1, x + 1, top + 1, pen), c.line(x1 - 1, top + 1, x1 - 1, top + 1, pen);
    c.line(x + 1, bottom - 1, x + 1, bottom - 1, pen), c.line(x1 - 1, bottom - 1, x1 - 1, bottom - 1, pen);
    x += w + 1, at = mark + 1;
  }
}

int paragraph(Canvas& c, int x, int end, int baseline, int step, int last, std::string_view s, const font::Face& f,
              bool mid, Ink ink) {
  if (s.find(kSwitch) != std::string_view::npos && !mid) {   // these are short: one line
    if (baseline <= last) switchText(c, x, baseline, s, hintFace(s, f, end - x), ink);
    return baseline + step;
  }
  const auto lines = text::wrap(s, f, end - x);
  for (size_t i = 0; i < lines.size(); i++) {
    if (baseline > last) break;
    std::string_view line = s.substr(lines[i].start, lines[i].length);
    std::string cut;
    if (baseline + step > last && i + 1 < lines.size()) {
      cut = text::fit(std::string(line) + " " + std::string(s.substr(lines[i + 1].start, lines[i + 1].length)), f, end - x);
      line = cut;
    }
    if (mid) centered(c, x, end, baseline, line, f, ink);
    else c.text(x, baseline, line, f, ink);
    baseline += step;
  }
  return baseline;
}

}  // namespace ui
