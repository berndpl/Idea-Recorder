// The drawing of a note's subject, for Home, the note and Sleep.
#include "core/ui/format.h"
#include "core/ui/metrics.h"

namespace ui {

using gfx::Canvas;
using gfx::Fill;
using gfx::Ink;
using gfx::Rect;

namespace {

struct Blob { int x, y, radius, weight; };

}  // namespace

// The same note always gets the same picture. "lowbias32" by Chris Wellons, released into the public domain:
// https://github.com/skeeto/hash-prospector
uint32_t mix(uint32_t v) {
  v ^= v >> 16, v *= 0x7feb352dU, v ^= v >> 15, v *= 0x846ca68bU;
  return v ^ (v >> 16);
}

namespace {
void drawTopic(Canvas& c, Rect r, const model::Insights& in, uint32_t seed, model::Style style, model::TopicText words,
               bool hero, bool processing, int labelTop) {
  uint32_t h = mix(seed * 2654435761u + 17);
  auto roll = [&](int n) { h = mix(h + 0x9e3779b9u); return int(h % uint32_t(n)); };
  if (style == model::Style::Auto || hero) {
    const auto automatic = model::Style(1 + roll(5));
    if (style == model::Style::Auto) style = automatic;
  }

  // Title left or right of the middle, up to three branches in the other corners.
  struct Label { std::string text; const font::Face* face; int x, y, w; };
  std::vector<Label> labels;
  const std::string& name = in.center.empty() ? in.title : in.center;
  {
    std::string t = text::width(name, font::title_l) <= r.w - 16 ? name : in.title;
    t = text::fit(t, font::title_l, r.w - 16);
    const int w = text::width(t, font::title_l), slack = r.w - 16 - w;
    const int x = hero ? r.x + r.w / 2 - w / 2 : r.x + 8 + (slack > 0 ? roll(slack + 1) / 2 : 0);
    labels.push_back({t, &font::title_l, x, r.y + r.h * 38 / 100 + roll(24), w});
  }
  const int cx = labels[0].x + labels[0].w / 2, cy = labels[0].y - 9;
  const uint32_t textureSeed = h;
  for (int i = 0; i < 3 && i < int(in.branches.size()); i++) {
    const std::string t = text::fit(in.branches[size_t(i)], font::label, r.w * 6 / 10);
    const int w = text::width(t, font::label), slack = r.w - 12 - w;
    static const int rows[] = {15, 64, 88};      // above, below, far below the title, in percent
    const int side = i == 1 ? (cx > r.x + r.w / 2 ? 1 : 0) : (cx > r.x + r.w / 2 ? 0 : 1);
    const int jitter = roll(slack / 4 + 1);
    int x = r.x + 6 + (side ? slack - jitter : slack / 4 + jitter);
    int y = r.y + r.h * rows[i] / 100 + roll(9);
    if (y > r.bottom() - 8) y = r.bottom() - 8;
    if (y > labels[0].y - 22 && y < labels[0].y + 20) y = i == 0 ? labels[0].y - 26 : labels[0].y + 22;
    labels.push_back({t, &font::label, x, y, w});
  }

  std::vector<Blob> blobs;
  const int coreWidth = hero ? r.w / 2 : labels[0].w;
  blobs.push_back({cx - coreWidth / 5, cy - 8, 34, 1000});
  blobs.push_back({cx + coreWidth / 6, cy + 10, 26, 600});
  for (size_t i = 1; i < labels.size(); i++)
    blobs.push_back({labels[i].x + labels[i].w / 2 + roll(17) - 8, labels[i].y - 5 + roll(13) - 6, 20 + roll(8), 760});
  // A soft hill: weight * R^2 / (R^2 + d^2), squared to make the foot steeper. Whole numbers only.
  auto field = [&](int x, int y) {
    int v = 0;
    for (const Blob& b : blobs) {
      const int dx = x - b.x, dy = y - b.y, q = b.radius * b.radius, d = dx * dx + dy * dy;
      const int k = (q << 10) / (q + d);
      v += b.weight * ((k * k) >> 10) >> 10;
    }
    return v;
  };

  // Keep the stars and rays in place when the labels and branches arrive.
  if (hero) h = textureSeed;
  switch (style) {
    case model::Style::Auto:
    case model::Style::Topography: {
      // A contour runs where neighbouring pixels lie in different steps.
      auto level = [](int v) { return v < 130 ? 0 : 1 + (v - 130) / 105; };
      std::vector<uint8_t> above(size_t(r.w) + 1), row(size_t(r.w) + 1);
      for (int y = 0; y <= r.h; y++) {
        for (int x = 0; x <= r.w; x++) row[size_t(x)] = uint8_t(level(field(r.x + x, r.y + y)));
        if (y) {
          for (int x = 0; x < r.w; x++) {
            const bool horizontal = above[size_t(x)] != row[size_t(x)];
            const bool vertical = above[size_t(x)] != above[size_t(x) + 1];
            // Skip alternate pixels along the contour. A checkerboard can erase a whole diagonal.
            if ((horizontal || vertical) && ((horizontal ? x : y) & 1)) c.set(r.x + x, r.y + y - 1, true);
          }
        }
        above.swap(row);
      }
      break;
    }
    case model::Style::Halftone:
      for (int y = r.y + 4; y < r.bottom(); y += 8)
        for (int x = r.x + 4 + ((y - r.y) / 8 & 1) * 4; x < r.right(); x += 8) {
          int d = field(x, y) / 110;
          if (d > 7) d = 7;
          for (int dy = -d / 2; dy <= d / 2; dy++)
            for (int dx = -d / 2; dx <= d / 2; dx++)
              if (d && 4 * (dx * dx + dy * dy) <= d * d) c.set(x + dx, y + dy, true);
        }
      break;
    case model::Style::Dither: {
      static const uint8_t bayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
      for (int y = r.y; y < r.bottom(); y++)
        for (int x = r.x; x < r.right(); x++)
          if (field(x, y) - 110 > bayer[(y & 3) * 4 + (x & 3)] * 58 + 20) c.set(x, y, true);
      break;
    }
    case model::Style::Constellation: {
      for (int i = 0; i < (processing ? 24 : 46); i++) {
        const int x = r.x + 3 + roll(r.w - 6), y = r.y + 3 + roll(r.h - 6), size = roll(7);
        c.set(x, y, true);
        if (size > 3) c.set(x + 1, y, true), c.set(x - 1, y, true), c.set(x, y + 1, true), c.set(x, y - 1, true);
        if (size > 5) c.set(x + 2, y, true), c.set(x - 2, y, true), c.set(x, y + 2, true), c.set(x, y - 2, true);
      }
      for (size_t i = 1; i < labels.size(); i++) {
        const int x = labels[i].x + labels[i].w / 2, y = labels[i].y + (labels[i].y < cy ? 8 : -20);
        const int mx = (cx + x) / 2 + roll(31) - 15, my = (cy + y) / 2 + roll(21) - 10;
        c.line(cx, cy, mx, my, Ink::Black), c.line(mx, my, x, y, Ink::Black);
        c.fill({mx - 2, my - 2, 5, 5}, Fill::Black), c.fill({x - 2, y - 2, 5, 5}, Fill::Black);
      }
      break;
    }
    case model::Style::Burst:
      for (int a = 0; a < 360; a += 6) {
        const int from = 26 + roll(8), to = 60 + roll(80);
        const int s = isin(a), k = icos(a);
        int x0 = cx + from * k / 1024, y0 = cy + from * s / 1024, x1 = cx + to * k / 1024, y1 = cy + to * s / 1024;
        const int steps = to - from;
        const int length = processing ? steps / 3 : steps;
        for (int i = 0; i <= length; i++) {
          const int x = x0 + (x1 - x0) * i / steps, y = y0 + (y1 - y0) * i / steps;
          if (x < r.x || y < r.y || x >= r.right() || y >= r.bottom()) break;
          c.set(x, y, true);
          if (a % 12 == 0 && i < steps / 2) c.set(x + 1, y, true);
        }
      }
      break;
  }
  if (words == model::TopicText::Off) return;
  const size_t shown = words == model::TopicText::Title ? 1 : labels.size();
  if (hero) {
    // Position the lettering after drawing the artwork so it clears the recording row.
    int baseline = labelTop;
    const size_t order[] = {1, 0, 2, 3};
    for (const size_t i : order) {
      if (i >= shown) continue;
      Label& l = labels[i];
      l.y = std::max(l.y, baseline + l.face->cap + 6);
      baseline = l.y;
    }
  }
  for (size_t i = shown; i-- > 0;) {
    const Label& l = labels[i];
    c.halo(l.x, l.y, l.text, *l.face, style == model::Style::Topography ? 3 : 2);
  }
  for (size_t i = 0; i < shown; i++) c.text(labels[i].x, labels[i].y, labels[i].text, *labels[i].face, Ink::Black);
}
}  // namespace

void topicPicture(Canvas& c, Rect r, const model::Insights& in, uint32_t seed, model::Style style, model::TopicText words) {
  drawTopic(c, r, in, seed, style, words, false, false, r.y);
}

void heroTopicPicture(Canvas& c, Rect r, const model::Insights* in, uint32_t seed, model::Style style, model::TopicText words,
                      int labelTop) {
  if (in) drawTopic(c, r, *in, seed, style, words, true, false, labelTop);
  else drawTopic(c, r, {}, seed, style, model::TopicText::Off, true, true, labelTop);
}

}  // namespace ui
