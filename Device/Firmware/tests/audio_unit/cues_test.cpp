// AC-SND-1: every sound is rendered and measured. The numbers are typed from the tables of spec 3.8, not taken
// from the program, and the measuring fits its own model of a fading, sinking note to the samples.
#include "core/sound/cues.h"

#include <array>
#include <cmath>
#include <functional>
#include <vector>

#include "tests/check.h"

using model::Theme;
using sound::Cue;

namespace {
constexpr double kPi = 3.14159265358979, kRef = 32768 * 0.60954;   // -4.3 dBFS

enum Kind { Pluck, Steady, Raspy, Hiss, Bar, Knock };
struct Want { Kind kind; double at, hz, fade, percent; };
struct Sound { const char* name; Cue cue; Theme theme; std::vector<Want> notes; double ends; };

const std::vector<Sound>& table() {
  using enum Cue;
  constexpr Theme P = Theme::Pluck, C = Theme::Click, S = Theme::Soft;
  static const std::vector<Sound> all = {
      {"starts", RecordingStarts, P, {{Pluck, 0, 880, 22, 100}, {Pluck, 70, 1320, 22, 100}}, 200},
      {"ends", RecordingEnds, P, {{Pluck, 0, 1320, 28, 85}, {Pluck, 80, 880, 28, 85}}, 210},
      {"select pluck", Select, P, {{Pluck, 0, 1319, 16, 55}}, 130},
      {"select click", Select, C, {{Pluck, 0, 2637, 3, 80}}, 130},
      {"select soft", Select, S, {{Pluck, 0, 659, 30, 75}}, 130},
      {"switch pluck", Switch, P, {{Pluck, 0, 988, 12, 45}}, 130},
      {"switch click", Switch, C, {{Pluck, 0, 1976, 2.5, 70}}, 130},
      {"switch soft", Switch, S, {{Pluck, 0, 523, 24, 65}}, 130},
      {"back pluck", Back, P, {{Pluck, 0, 1319, 14, 50}, {Pluck, 45, 880, 14, 50}}, 175},
      {"back click", Back, C, {{Pluck, 0, 1976, 3, 70}, {Pluck, 30, 1319, 3, 70}}, 160},
      {"back soft", Back, S, {{Pluck, 0, 659, 30, 65}, {Pluck, 60, 440, 30, 65}}, 190},
      {"settings pluck", SettingsHeld, P, {{Pluck, 0, 1568, 22, 80}}, 130},
      {"settings click", SettingsHeld, C, {{Pluck, 0, 2637, 3, 80}, {Pluck, 35, 3520, 3, 80}}, 165},
      {"settings soft", SettingsHeld, S, {{Pluck, 0, 784, 40, 85}}, 130},
      {"home pluck", HomeHeld, P, {{Pluck, 0, 988, 12, 64}, {Pluck, 60, 784, 30, 64}}, 190},
      {"home click", HomeHeld, C, {{Pluck, 0, 1976, 2.5, 75}, {Pluck, 55, 1568, 13, 75}}, 185},
      {"home soft", HomeHeld, S, {{Pluck, 0, 523, 24, 78}, {Pluck, 80, 415, 34, 78}}, 210},
      {"sync", SyncDone, P, {{Steady, 0, 1047, 20, 55}, {Steady, 40, 1319, 20, 55}, {Steady, 80, 1568, 20, 55}}, 210},
      {"attached", ComputerAttached, P, {{Steady, 0, 523, 20, 55}, {Steady, 40, 659, 20, 55}, {Steady, 80, 784, 20, 55}}, 210},
      {"detached", ComputerDetached, P, {{Steady, 0, 784, 20, 55}, {Steady, 40, 659, 20, 55}, {Steady, 80, 523, 20, 55}}, 210},
      {"deleted pluck", Deleted, P, {{Pluck, 0, 1760, 12, 55}, {Pluck, 45, 880, 12, 55}, {Pluck, 90, 440, 34, 65}}, 220},
      {"deleted click", Deleted, C, {{Pluck, 0, 2637, 3, 75}, {Pluck, 30, 1319, 3, 80}, {Pluck, 60, 659, 13, 85}}, 190},
      {"deleted soft", Deleted, S, {{Pluck, 0, 880, 26, 60}, {Pluck, 65, 587, 28, 65}, {Pluck, 130, 392, 44, 80}}, 260},
      {"screenshot", Screenshot, P, {{Hiss, 0, 0, 4, 150}, {Hiss, 65, 0, 7, 120}}, 110},
      {"text", TextReady, P, {{Raspy, 0, 1040, 45, 18}, {Raspy, 63, 1560, 65, 13}}, 128},
      {"volume 20", Volume20, P, {{Bar, 0, 523, 30, 35}, {Knock, 0, 523 * 3.9, 6, 8.75}}, 160},
      {"volume 40", Volume40, P, {{Bar, 0, 587, 30, 35}, {Knock, 0, 587 * 3.9, 6, 8.75}}, 160},
      {"volume 60", Volume60, P, {{Bar, 0, 659, 30, 35}, {Knock, 0, 659 * 3.9, 6, 8.75}}, 160},
      {"volume 80", Volume80, P, {{Bar, 0, 784, 30, 35}, {Knock, 0, 784 * 3.9, 6, 8.75}}, 160},
      {"volume 100", Volume100, P, {{Bar, 0, 880, 30, 35}, {Knock, 0, 880 * 3.9, 6, 8.75}}, 160},
      {"connect opens", ConnectOpens, P, {{Raspy, 0, 1450, 14, 21}}, 14},
      {"connect closes", ConnectCloses, P, {{Raspy, 0, 650, 18, 16}}, 18},
  };
  return all;
}

std::vector<int16_t> render(Cue cue, Theme theme, int volume, int rate = 16000, size_t block = 160) {
  sound::CueStream stream(cue, theme, volume, rate);
  std::vector<int16_t> out(stream.samples() + block, 0x55);
  size_t n = 0;
  while (const size_t got = stream.render(&out[n], block)) n += got;
  out.resize(n);
  return out;
}

struct Fit { double hz, sink, fade, level, error; };

// Least squares for the strength and phase of one note of a given pitch, sink and fade.
double strength(const std::vector<double>& x, size_t from, size_t to, double rate, Kind kind, Fit& f, std::vector<double>* rest) {
  double cc = 0, ss = 0, cs = 0, xc = 0, xs = 0, xx = 0;
  const double glide = kind == Bar ? 0.160 : 0.130;
  const auto wave = [&](size_t i, double& c, double& s) {
    const double t = double(i - from) / rate;
    // Pitch: a straight line down.
    const double turns = f.hz * (t - (1 - f.sink) * t * t / glide / 2);
    const double e = kind == Raspy ? std::max(0.0, 1 - t * 1000 / f.fade) : std::exp(-t * 1000 / f.fade);
    c = e * std::cos(2 * kPi * turns), s = e * std::sin(2 * kPi * turns);
  };
  for (size_t i = from; i < to; i++) {
    double c, s;
    wave(i, c, s);
    cc += c * c, ss += s * s, cs += c * s, xc += x[i] * c, xs += x[i] * s, xx += x[i] * x[i];
  }
  const double det = cc * ss - cs * cs, a = (xc * ss - xs * cs) / det, b = (xs * cc - xc * cs) / det;
  f.level = std::hypot(a, b), f.error = xx - a * xc - b * xs;
  if (rest) for (size_t i = from; i < rest->size(); i++) {
    double c, s;
    wave(i, c, s);
    (*rest)[i] -= a * c + b * s;
  }
  return f.error;
}

// Searches pitch, sink and fade, starting well away from the expected values.
Fit measure(std::vector<double>& x, size_t from, size_t to, double rate, const Want& w) {
  Fit best{w.hz, 1, w.fade * 1.3, 0, 1e300};
  if (w.kind == Pluck) best.sink = 0.9;
  const Fit start = best;
  for (double p = 0.94; p <= 1.06; p += 0.0025)
    for (double k = 0.9; k <= 1.1; k += 0.02) {
      if (w.kind == Raspy || w.kind == Knock) k = 2;                   // once, as it is
      Fit f = start;
      f.hz *= p, f.sink *= k > 1.5 ? 1 : k;
      if (strength(x, from, to, rate, w.kind, f, nullptr) < best.error) best = f;
    }
  double step[3] = {0.004, 0.02, 0.1};
  for (int round = 0; round < 60; round++)
    for (int d = 0; d < 3; d++) {
      if (d == 1 && (w.kind == Raspy || w.kind == Knock)) continue;    // too short to show a sink
      bool better = false;
      for (double sign : {-1.0, 1.0}) {
        Fit f = best;
        (d == 0 ? f.hz : d == 1 ? f.sink : f.fade) *= 1 + sign * step[d];
        if (strength(x, from, to, rate, w.kind, f, nullptr) < best.error) best = f, better = true;
      }
      if (!better) step[d] *= 0.7;
    }
  strength(x, from, to, rate, w.kind, best, &x);
  return best;
}

bool near(const char* name, const char* what, double got, double want, double share) {
  if (std::abs(got / want - 1) <= share) return true;
  std::printf("  %s: %s is %.3f, the table says %.3f\n", name, what, got, want);
  return false;
}
constexpr double kDb = 0.1087;         // -1 dB, the tighter side of 1 dB
double rms(const std::vector<double>& x, size_t from, size_t to) {
  double sum = 0;
  for (size_t i = from; i < to; i++) sum += x[i] * x[i];
  return std::sqrt(sum / double(to - from));
}
// Noise: slope of the logarithm of the loudness of short pieces.
double noiseFade(const std::vector<double>& x, size_t from, double rate, double span) {
  double n = 0, st = 0, sy = 0, stt = 0, sty = 0;
  const size_t piece = size_t(rate / 1000 * span / 12);
  for (size_t k = 0; k < 12; k++) {
    const double t = (double(k) + 0.5) * double(piece) / rate * 1000, y = std::log(rms(x, from + k * piece, from + (k + 1) * piece));
    n++, st += t, sy += y, stt += t * t, sty += t * y;
  }
  return -(n * stt - st * st) / (n * sty - st * sy);
}
double brightness(const std::vector<double>& x, size_t from, size_t to) {  // 2 for white noise, up to 4
  double d = 0, e = 0;
  for (size_t i = from + 1; i < to; i++) d += (x[i] - x[i - 1]) * (x[i] - x[i - 1]), e += x[i] * x[i];
  return d / e;
}
size_t onset(const std::vector<double>& x, size_t from, double level) {
  while (from < x.size() && std::abs(x[from]) < level) from++;
  return from;
}

bool examine(const Sound& s, int rate) {
  const std::vector<int16_t> pcm = render(s.cue, s.theme, 100, rate);
  std::vector<double> x(pcm.begin(), pcm.end());
  const double perMs = rate / 1000.0;
  bool ok = near(s.name, "length", double(pcm.size()) / perMs, s.ends, 0.005);
  for (size_t k = 0; k < s.notes.size(); k++) {
    const Want& w = s.notes[k];
    const double level = w.percent / 100 * kRef;
    const size_t from = size_t(std::lround(w.at * perMs));
    // Up to the next note, or as long as this one is worth listening to.
    size_t to = std::min(pcm.size(), from + size_t(std::min(w.fade * 5, 126.0) * perMs));
    if (k + 1 < s.notes.size() && s.notes[k + 1].at > w.at) to = std::min(to, size_t(s.notes[k + 1].at * perMs));
    // Start: earlier notes are already taken away, so the first strong sample belongs to this one.
    if (w.kind != Knock) {
      const size_t first = onset(x, from > 80 ? from - 80 : 0, level * 0.25);
      if (std::abs(double(first) - w.at * perMs) > 2 * perMs) ok = near(s.name, "start", double(first) / perMs, w.at, 0);
    }
    // Rise: within the first moment the note is as loud as it will ever be.
    if (w.kind == Pluck || w.kind == Steady || w.kind == Hiss) {
      double early = 0, all = 0;
      for (size_t i = from; i < to; i++) all = std::max(all, std::abs(x[i])), early = i < from + size_t(0.6 * perMs) ? all : early;
      ok &= near(s.name, "early peak", early, all, 0.1);
      ok &= near(s.name, "highest sample", all, level, kDb);
    }
    if (w.kind == Hiss) {
      ok &= near(s.name, "noise fade", noiseFade(x, from, rate, w.fade * 3), w.fade, 0.1);
      ok &= brightness(x, from, to) > 2.6;
      // No tone: no pitch may hold more than a small part of the energy.
      double total = 0;
      for (size_t i = from; i < to; i++) total += x[i] * x[i];
      for (double hz = 200; hz < 8000; hz += 50) {
        Fit f{hz, 1, w.fade, 0, 0};
        if (strength(x, from, to, rate, Steady, f, nullptr) < 0.6 * total) ok = false, std::printf("  %s has a tone at %.0f Hz\n", s.name, hz);
      }
      continue;
    }
    if (w.kind == Raspy) {
      double peak = 0;
      for (size_t i = from; i < to; i++) peak = std::max(peak, std::abs(x[i]));
      ok &= near(s.name, "highest sample", peak, level, kDb);
    }
    const size_t settled = w.kind == Bar || w.kind == Knock ? from + size_t(2 * perMs) : from;
    // Measured after the rise; pitch and strength are carried back to the start.
    Want shifted = w;
    Fit f;
    if (settled == from) {             // from the second sample on, when the note has reached its level
      const size_t skip = w.kind == Raspy ? 0 : 1;
      f = measure(x, from + skip, to, rate, w), f.level *= std::exp(double(skip) / perMs / f.fade);
    }
    else {
      const double glide = 160, sink = w.kind == Bar ? 0.97 : 1;
      const double back = std::pow(sink, 2 / glide);
      shifted.hz *= back;
      f = measure(x, settled, to, rate, shifted);
      f.hz /= back, f.level *= std::exp(2 / f.fade);
    }
    ok &= near(s.name, "pitch", f.hz, w.hz, 0.01);
    ok &= near(s.name, "fade", f.fade, w.fade, 0.1);
    if (w.kind == Pluck && w.fade > 5) ok &= near(s.name, "sink", f.sink, 0.85, 0.01);
    if (w.kind == Pluck && w.fade <= 5) ok &= near(s.name, "sink", f.sink, 0.85, 0.05);
    if (w.kind == Steady) ok &= near(s.name, "steady pitch", f.sink, 1, 0.01);
    if (w.kind == Bar) ok &= near(s.name, "sink", f.sink, 0.97, 0.01);
    ok &= near(s.name, "level", f.level, w.kind == Raspy ? level * 2 / 3 : level, kDb);
    if (w.kind == Raspy) {             // what is left is the noise: a third of the whole, white
      double square = 0;
      for (size_t i = from; i < to; i++) square += std::pow(1 - double(i - from) / perMs / w.fade, 2);
      ok &= near(s.name, "raspy edge", std::sqrt(rms(x, from, to) * rms(x, from, to) * double(to - from) / square), level / 3, kDb);
    }
  }
  return ok;
}
}  // namespace

TEST(AC_SND_1_every_sound_measures_as_the_tables_say) {
  CHECK_EQ(int(table().size()), 32);
  for (const Sound& s : table()) CHECK(examine(s, 16000));
}
TEST(AC_SND_1_radio_volume_notes_measure_the_same_at_24_kHz) {
  for (const Sound& s : table()) if (s.notes[0].kind == Bar) CHECK(examine(s, 24000));
}
TEST(AC_SND_1_chimes_and_events_do_not_depend_on_the_theme) {
  for (int c = 0; c < sound::kCues; c++)
    if (!sound::isKey(Cue(c)) && Cue(c) != Cue::Deleted)
      for (Theme t : {Theme::Click, Theme::Soft}) CHECK(render(Cue(c), t, 80) == render(Cue(c), Theme::Pluck, 80));
}
TEST(REQ_SND_4_every_sound_follows_the_volume) {
  for (const Sound& s : table()) {
    const auto full = render(s.cue, s.theme, 100);
    for (int volume : {20, 40, 60, 80}) {
      const auto part = render(s.cue, s.theme, volume);
      CHECK_EQ(part.size(), full.size());
      bool same = true;
      for (size_t i = 0; i < part.size(); i++) same &= std::abs(part[i] - full[i] * volume / 100.0) <= 1.0;
      CHECK(same);
    }
  }
  CHECK(sound::volumeNote(20) == Cue::Volume20 && sound::volumeNote(60) == Cue::Volume60 && sound::volumeNote(100) == Cue::Volume100);
}
TEST(cues_are_the_same_in_blocks_of_any_size_and_end_in_silence) {
  for (const Sound& s : table()) {
    const auto whole = render(s.cue, s.theme, 80, 16000, 4096);
    for (size_t block : {1, 7, 160}) CHECK(render(s.cue, s.theme, 80, 16000, block) == whole);
    CHECK(std::abs(whole.back()) < 400 && whole.front() != 0x55);
  }
}
TEST(radio_dips_to_half_under_a_volume_note_and_returns) {
  sound::CueStream with(Cue::Volume60, Theme::Pluck, 60, 24000), plain(Cue::Volume60, Theme::Pluck, 60, 24000);
  std::vector<int16_t> stream(24000 / 4, 10000), note(stream.size(), 0);
  with.mix(stream.data(), stream.size());
  plain.render(note.data(), note.size());
  const auto under = [&](double ms) { const size_t i = size_t(ms * 24); return (stream[i] - note[i]) / 10000.0; };
  CHECK(std::abs(under(1.1) - 0.52) < 0.03);
  CHECK(std::abs(under(30) - (1 - 0.5 / 2.718)) < 0.02);
  CHECK(std::abs(under(170) - 1) < 0.001);
  // Any other sound is added without a dip, and never wraps around.
  sound::CueStream loud(Cue::Screenshot, Theme::Pluck, 100);
  std::vector<int16_t> full(2000, 32000);
  loud.mix(full.data(), full.size());
  for (int16_t v : full) CHECK(v > 0);
}
