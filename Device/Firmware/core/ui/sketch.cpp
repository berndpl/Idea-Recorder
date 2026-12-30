// Draw the loudness of a recording as a wax crayon stroke from left to right.
// Loud parts are tall and heavy. Quiet parts are low and light. The same renderer fills the Hero and list views.
#include <algorithm>
#include <cmath>
#include <vector>

#include "core/ui/metrics.h"

namespace ui {

using gfx::Canvas;
using gfx::Rect;

namespace {

struct Spot { float x, y, loud; };
using Path = std::vector<Spot>;

struct Chance {                              // the same row of numbers for the same recording
  uint32_t state;
  float operator()() { return float(mix(state++) & 0xFFFF) / 65536.0f; }
};

// Loudness of `n` equal stretches, 0 to 1: half the average, half the loudest moment, so that a short call is not averaged away. The
// loudest stretch counts as full, so that a quiet voice fills the page too; a recording that is nearly silent stays low. The stored
// steps are square roots (level.cpp); the power takes part of that back, or loud and quiet would look much alike.
std::vector<float> stretches(const uint8_t* wave, int n) {
  std::vector<float> out;
  float most = 0.2f;
  for (int i = 0; i < n; i++) {
    const int from = i * model::kWaveBars / n, to = (i + 1) * model::kWaveBars / n;
    int sum = 0, peak = 0;
    for (int k = from; k < to; k++) sum += wave[k], peak = std::max(peak, int(wave[k]));
    out.push_back((float(sum) / float(to - from) + float(peak)) / 30);
    most = std::max(most, out.back());
  }
  for (float& v : out) v = std::pow(v / most, 1.6f);
  return out;
}

// A curve through all points (Catmull-Rom).
Path smooth(const Path& p) {
  constexpr int kSteps = 12;
  Path out;
  out.reserve(p.size() * kSteps);
  const auto at = [](float a, float b, float c, float d, float t) {
    return 0.5f * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t * t * t);
  };
  for (size_t i = 0; i + 1 < p.size(); i++) {
    const Spot a = p[i ? i - 1 : 0], b = p[i], c = p[i + 1], d = p[std::min(i + 2, p.size() - 1)];
    for (int k = 0; k < kSteps; k++) {
      const float t = float(k) / kSteps;
      out.push_back({at(a.x, b.x, c.x, d.x, t), at(a.y, b.y, c.y, d.y, t), b.loud + (c.loud - b.loud) * t});
    }
  }
  out.push_back(p.back());
  return out;
}

// To and fro across the page. The lean follows the motion of a hand.
constexpr float kScrubReach = 10.5f;
Path scrub(const uint8_t* wave, Chance& chance) {
  constexpr int kStrokes = model::kWaveBars / 4;  // Four recorded level samples per stroke at every size.
  const std::vector<float> loud = stretches(wave, kStrokes);
  Path p;
  for (int i = 0; i < kStrokes; i++) {
    const float l = loud[size_t(i)], w = 0.7f + 4.3f * l, y = float(i);
    const float low = w * (0.9f + 0.2f * chance()), high = w * (0.9f + 0.2f * chance());
    p.push_back({y - 0.09f * low, low, l});
    p.push_back({y + 0.5f + 0.09f * high, -high, l});
  }
  return smooth(p);
}

// `thick` is the width of the stroke in pixels. Every pixel is decided on its own, so no second picture is needed in memory.
void stroke(Canvas& c, Rect r, const Path& p, float thick, bool on, uint32_t seed) {
  const float bare = 0.24f * std::min(1.0f, 0.3f + thick / 11);        // with all the grain a thin stroke would fall apart
  const auto dab = [&](float cx, float cy, float radius) {
    const int x0 = std::max(r.x, int(cx - radius)), x1 = std::min(r.right() - 1, int(cx + radius) + 1);
    const int y0 = std::max(r.y, int(cy - radius)), y1 = std::min(r.bottom() - 1, int(cy + radius) + 1);
    const float limit = radius * radius;
    for (int y = y0; y <= y1; y++)
      for (int x = x0; x <= x1; x++) {
        const float dx = float(x) - cx, dy = float(y) - cy, d = (dx * dx + dy * dy) / limit;
        if (d > 1) continue;
        // Wax misses the low places in the paper, more so at the edge of the stroke.
        const uint32_t fine = mix(seed + uint32_t(y * 256 + x)) & 0xFF;
        const uint32_t coarse = mix(seed + uint32_t(y / 2 * 256 + (x + y / 3) / 2 + 65536)) & 0xFF;
        if (float(fine * 9 + coarse * 7) / 4096.0f < bare + 0.42f * d * d) continue;
        c.set(x, y, !on);
      }
  };
  for (size_t i = 1; i < p.size(); i++) {
    const float dx = p[i].x - p[i - 1].x, dy = p[i].y - p[i - 1].y, part = std::hypot(dx, dy);
    if (part < 0.01f) continue;
    const int steps = std::max(1, int(std::ceil(part)));
    for (int k = 0; k < steps; k++) {
      const float f = float(k) / float(steps);
      const float weight = 0.7f + 0.3f * (p[i - 1].loud + (p[i].loud - p[i - 1].loud) * f);
      dab(p[i - 1].x + dx * f, p[i - 1].y + dy * f, thick / 2 * weight);
    }
  }
}

}  // namespace

void sketch(Canvas& c, Rect r, const uint8_t (&wave)[model::kWaveBars], uint32_t number, bool on) {
  if (r.w < 16 || r.h < 8) return;
  const uint32_t seed = mix(number);
  const float scale = std::min(8.0f, 0.68f * std::sqrt(float(r.h)));
  const float thick = std::max(scale, 0.5f * scale + 2.4f), pad = thick / 2 + 1;
  const float w = float(r.w - 1) - 2 * pad, h = float(r.h - 1) - 2 * pad;
  Chance chance{seed};
  Path p = scrub(wave, chance);
  float x0 = p[0].x, x1 = x0, y0 = p[0].y, y1 = y0;
  for (const Spot& q : p) x0 = std::min(x0, q.x), x1 = std::max(x1, q.x), y0 = std::min(y0, q.y), y1 = std::max(y1, q.y);
  // Time fills the width. Height follows the sound around the middle of the cell.
  const float sx = w / (x1 - x0), sy = h / std::max(kScrubReach, y1 - y0);
  const float left = float(r.x) + pad;
  const float top = float(r.y) + pad + (h - (y1 - y0) * sy) / 2;
  for (Spot& q : p) q = {left + (q.x - x0) * sx, top + (q.y - y0) * sy, q.loud};
  stroke(c, r, p, thick, on, seed);
}

}  // namespace ui
