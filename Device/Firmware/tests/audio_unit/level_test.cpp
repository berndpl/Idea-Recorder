#include "core/audio/level.h"

#include <cmath>
#include <random>
#include <vector>

#include "core/audio/moments.h"
#include "core/audio/ring.h"
#include "tests/check.h"

namespace {
using Pcm = std::vector<int16_t>;
constexpr double kPi = 3.14159265358979;

Pcm silence(double ms, int offset = 0) { return Pcm(size_t(ms * 16), int16_t(offset)); }
void tone(Pcm& x, double fromMs, double ms, double dbfs, double hz) {
  const double level = 32768 * std::pow(10, dbfs / 20);
  const size_t from = size_t(fromMs * 16);
  for (size_t i = 0; i < size_t(ms * 16); i++) x[from + i] = int16_t(x[from + i] + std::lround(level * std::sin(2 * kPi * hz * double(i) / 16000 + 0.3)));
}
// Invented speech: a buzzing voice of 120 Hz with a few formant-like partials, in syllables of a quarter second.
Pcm speech(double ms, int offset = 0) {
  Pcm x(size_t(ms * 16));
  for (size_t i = 0; i < x.size(); i++) {
    const double t = double(i) / 16000, syllable = std::pow(std::sin(kPi * std::fmod(t, 0.25) / 0.25), 2);
    double v = 0;
    for (int k : {1, 2, 4, 5, 9, 17}) v += std::sin(2 * kPi * 120 * k * t + k) / k;
    x[i] = int16_t(offset + std::lround(3000 * syllable * v));
  }
  return x;
}
bool usable(const Pcm& x, size_t block = 512) {
  static std::vector<int16_t> room(audio::LevelMeter::kStretch);
  audio::LevelMeter m(room.data());
  for (size_t i = 0; i < x.size(); i += block) m.add(&x[i], std::min(block, x.size() - i));
  CHECK_EQ(m.samples(), uint32_t(x.size()));
  return m.usable();
}
}  // namespace

TEST(AC_REC_4_speech_of_1_9_s_is_discarded_and_2_1_s_is_kept) {
  CHECK(!usable(speech(1900)));
  CHECK(usable(speech(2100)));
  CHECK(!usable(speech(1999.9)));
  CHECK(usable(speech(2000)));
  CHECK(usable(speech(2100, 900)));
}
TEST(AC_REC_4_silence_of_5_s_is_discarded) {
  CHECK(!usable(silence(5000)));
  for (int offset : {-3000, -70, 66, 1200}) CHECK(!usable(silence(5000, offset)));
  // The quiet hiss of a microphone, 4 dB below the limit as a whole though not in each sample.
  std::mt19937 random(7);
  std::normal_distribution<double> hiss(200, 29);
  Pcm x(5 * 16000);
  for (auto& v : x) v = int16_t(std::lround(hiss(random)));
  CHECK(!usable(x));
}
TEST(REQ_REC_5_needs_80_ms_of_sound_in_total) {
  for (int offset : {0, 500, -2500})
    for (double at : {0.0, 13.7, 1957.3, 3123.4, 4918.0})           // also across and after the 2 s stretches
      for (double hz : {200.0, 440.0, 1000.0, 3100.0}) {
        Pcm x = silence(5000, offset);
        tone(x, at, 79, -20, hz);
        CHECK(!usable(x));
        x = silence(5000, offset);
        tone(x, at, 81, -20, hz);
        CHECK(usable(x, 333));
      }
  // In total: many short sounds count together.
  for (double each : {19.75, 20.25}) {
    Pcm x = silence(4000, 300);
    for (int k = 0; k < 4; k++) tone(x, 100 + 900 * k + 0.4 * k, each, -20, 1000);
    CHECK_EQ(usable(x), each > 20);
  }
}
TEST(REQ_REC_5_level_limit_is_about_minus_54_dBFS) {
  for (double hz : {150.0, 440.0, 1000.0}) {
    Pcm x = silence(3000, 400);
    tone(x, 500, 1000, -56, hz);
    CHECK(!usable(x));
    x = silence(3000, 400);
    tone(x, 500, 1000, -52, hz);
    CHECK(usable(x));
  }
}
TEST(REQ_REC_5_level_limit_to_half_a_decibel) {
  for (double hz : {440.0, 1000.0})
    for (double level : {-54.6, -53.6}) {
      Pcm x = silence(3000, 400);
      tone(x, 500, 1000, level, hz);
      CHECK_EQ(usable(x), level > -54);
    }
  // The effective value on its own: noise with high peaks counts from about 46 on.
  for (int effective : {44, 49}) {
    Pcm x = silence(3000, 0);
    for (size_t i = 8000; i < 24000; i++) x[i] = int16_t(i % 8 < 2 ? (i % 2 ? 2 : -2) * effective : 0);   // peaks twice the effective value
    CHECK_EQ(usable(x), effective > 46);
  }
}
TEST(waveform_shows_loudness_over_time_at_any_length) {
  static std::vector<int16_t> room(audio::LevelMeter::kStretch);
  for (double seconds : {2.0, 2.1, 7.0, 61.0, 600.0}) {
    // Loud, silent, 8 dB quieter, silent: in quarters, on top of an offset.
    Pcm x = silence(seconds * 1000, 700);
    tone(x, 0, seconds * 250, -12, 440), tone(x, seconds * 500, seconds * 250, -20, 440);
    audio::LevelMeter m(room.data());
    m.add(x.data(), x.size());
    uint8_t bars[model::kWaveBars];
    m.wave(bars);
    for (int i = 0; i < model::kWaveBars; i++) {
      if (i % 12 == 0 || i % 12 == 11) continue;                    // bars at the borders are mixtures
      CHECK_EQ(int(bars[i]), i < 12 ? 15 : i < 24 ? 0 : i < 36 ? 9 : 0);
    }
  }
  audio::LevelMeter empty(room.data());
  uint8_t bars[model::kWaveBars];
  empty.wave(bars);
  for (uint8_t b : bars) CHECK_EQ(int(b), 0);
}
TEST(AC_REC_6_moments_need_250_ms_between_them) {
  std::vector<uint32_t> room(audio::kMostMoments);
  audio::Moments m(room.data());
  CHECK_EQ(m.add(1000), 1u);
  CHECK_EQ(m.add(1100), 0u);
  CHECK_EQ(m.add(2000), 2u);
  CHECK(std::vector<uint32_t>(m.begin(), m.end()) == (std::vector<uint32_t>{1000, 2000}));
  CHECK_EQ(m.add(2249), 0u);
  CHECK_EQ(m.add(2250), 3u);
  CHECK_EQ(m.add(2501), 4u);
  m.reset();
  CHECK_EQ(m.add(0), 1u);              // an hour full of them fits
  uint32_t last = 1;
  for (uint32_t ms = 250; ms <= 3600000; ms += 250) last = m.add(ms);
  CHECK_EQ(last, audio::kMostMoments);
  CHECK_EQ(m.add(3700000), 0u);
}
TEST(ring_keeps_order_and_refuses_what_does_not_fit) {
  std::vector<int16_t> room(100);
  audio::Ring ring;
  ring.use(room.data(), 100);
  int16_t in[70], next = 0, expect = 0;
  for (int round = 0; round < 50; round++) {
    for (int i = 0; i < 70; i++) in[i] = int16_t(next + i);
    next = int16_t(next + int(ring.write(in, 70)));
    for (int k = 0; k < 2; k++) {
      const auto span = ring.peek(33);
      for (size_t i = 0; i < span.count; i++) CHECK_EQ(span.data[i], expect++);
      ring.consume(span.count);
    }
    CHECK(ring.filled() <= 100);
  }
  CHECK(expect > 2000);
}
