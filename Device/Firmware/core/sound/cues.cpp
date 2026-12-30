#include "core/sound/cues.h"

#include <algorithm>
#include <cmath>

namespace sound {

namespace {
// The device's voice: full level almost at once, dies away from the first moment, sinks by 15 % in 130 ms.
// The sine starts at zero, so a rise of one sample is enough to avoid a click; a longer one would
// swallow the Click theme, which fades within 3 ms.
constexpr float kRise = 0.0625f, kNote = 130;
constexpr Strike note(float at, float hz, float fade, float percent) {
  return {at, kNote, hz, hz * 0.85f, kNote, kRise, fade, percent / 100, 0, 0};
}
constexpr Strike steady(float at, float hz, float fade, float percent) {
  return {at, kNote, hz, hz, kNote, kRise, fade, percent / 100, 0, 0};
}
// Fades in a straight line. The level is shared two to one between sine and noise.
constexpr Strike raspy(float at, float hz, float length, float percent) {
  return {at, length, hz, hz, length, 0, 0, percent / 150, percent / 300, 128};
}
constexpr Strike click(float at, float length, float fade, float percent) {
  return {at, length, 0, 0, 1, 0, fade, 0, percent / 100, 205};
}

constexpr Strike kStarts[] = {note(0, 880, 22, 100), note(70, 1320, 22, 100)};
constexpr Strike kEnds[] = {note(0, 1320, 28, 85), note(80, 880, 28, 85)};

// By theme: Pluck, Click, Soft.
constexpr Strike kSelect[3][1] = {{note(0, 1319, 16, 55)}, {note(0, 2637, 3, 80)}, {note(0, 659, 30, 75)}};
constexpr Strike kSwitch[3][1] = {{note(0, 988, 12, 45)}, {note(0, 1976, 2.5f, 70)}, {note(0, 523, 24, 65)}};
constexpr Strike kBack[3][2] = {{note(0, 1319, 14, 50), note(45, 880, 14, 50)},
                                {note(0, 1976, 3, 70), note(30, 1319, 3, 70)},
                                {note(0, 659, 30, 65), note(60, 440, 30, 65)}};
constexpr Strike kSettingsPluck[] = {note(0, 1568, 22, 80)};
constexpr Strike kSettingsClick[] = {note(0, 2637, 3, 80), note(35, 3520, 3, 80)};
constexpr Strike kSettingsSoft[] = {note(0, 784, 40, 85)};
constexpr Strike kHome[3][2] = {{note(0, 988, 12, 64), note(60, 784, 30, 64)},
                                {note(0, 1976, 2.5f, 75), note(55, 1568, 13, 75)},
                                {note(0, 523, 24, 78), note(80, 415, 34, 78)}};

// Falls away: one step further down than Back, and the last note rings longer.
constexpr Strike kDeleted[3][3] = {{note(0, 1760, 12, 55), note(45, 880, 12, 55), note(90, 440, 34, 65)},
                                   {note(0, 2637, 3, 75), note(30, 1319, 3, 80), note(60, 659, 13, 85)},
                                   {note(0, 880, 26, 60), note(65, 587, 28, 65), note(130, 392, 44, 80)}};

constexpr Strike kSync[] = {steady(0, 1047, 20, 55), steady(40, 1319, 20, 55), steady(80, 1568, 20, 55)};
constexpr Strike kAttached[] = {steady(0, 523, 20, 55), steady(40, 659, 20, 55), steady(80, 784, 20, 55)};
constexpr Strike kDetached[] = {steady(0, 784, 20, 55), steady(40, 659, 20, 55), steady(80, 523, 20, 55)};
constexpr Strike kShutter[] = {click(0, 40, 4, 150), click(65, 45, 7, 120)};
constexpr Strike kText[] = {raspy(0, 1040, 45, 18), raspy(63, 1560, 65, 13)};
constexpr Strike kOpens[] = {raspy(0, 1450, 14, 21)};
constexpr Strike kCloses[] = {raspy(0, 650, 18, 16)};

// A struck bar: the note, and a short knock at 3.9 times its pitch.
struct Bar { Strike strike[2]; };
constexpr Bar bar(float hz) {
  return {{{0, 160, hz, hz * 0.97f, 160, 1, 30, 0.35f, 0, 0},
           {0, 60, hz * 3.9f, hz * 3.9f, 160, 1, 6, 0.0875f, 0, 0}}};
}
constexpr Bar kVolume[] = {bar(523), bar(587), bar(659), bar(784), bar(880)};

// The last moments before a note ends are led to zero, because a slow fade has not quite got there.
constexpr float kRelease = 2;
}  // namespace

Cue volumeNote(int volume) { return Cue(int(Cue::Volume20) + std::clamp(volume / 20, 1, 5) - 1); }

std::span<const Strike> strikes(Cue cue, model::Theme theme) {
  const size_t t = std::min<size_t>(size_t(theme), 2);
  switch (cue) {
    case Cue::RecordingStarts: return kStarts;
    case Cue::RecordingEnds: return kEnds;
    case Cue::Select: return kSelect[t];
    case Cue::Switch: return kSwitch[t];
    case Cue::Back: return kBack[t];
    case Cue::SettingsHeld:
      if (theme == model::Theme::Click) return kSettingsClick;
      if (theme == model::Theme::Soft) return kSettingsSoft;
      return kSettingsPluck;
    case Cue::HomeHeld: return kHome[t];
    case Cue::SyncDone: return kSync;
    case Cue::ComputerAttached: return kAttached;
    case Cue::ComputerDetached: return kDetached;
    case Cue::Deleted: return kDeleted[t];
    case Cue::Screenshot: return kShutter;
    case Cue::TextReady: return kText;
    case Cue::Volume20: case Cue::Volume40: case Cue::Volume60: case Cue::Volume80: case Cue::Volume100:
      return kVolume[size_t(cue) - size_t(Cue::Volume20)].strike;
    case Cue::ConnectOpens: return kOpens;
    case Cue::ConnectCloses: return kCloses;
  }
  return {};
}

CueStream::CueStream(Cue cue, model::Theme theme, int volume, int sampleRate) : dip_(isVolumeNote(cue) ? 0.5f : 0) {
  const float perMs = float(sampleRate) / 1000;
  const auto samples = [&](float ms) { return uint32_t(std::lround(ms * perMs)); };
  const float loud = kReferencePeak * gain(volume);
  for (const Strike& s : strikes(cue, theme)) {
    Voice& v = voices_[count_++];
    v.begin = samples(s.at), v.end = v.begin + samples(s.length);
    v.glideEnd = v.begin + samples(s.glide);
    v.rise = samples(s.rise);
    v.step = s.hz / float(sampleRate);
    // Above 2 kHz a period has so few samples that none may meet its peak before a short note has faded.
    // Such a note starts a little later in its period, so that its second sample is the peak.
    if (v.step > 0.125f) v.phase = 0.25f - v.step;
    v.sink = (s.toHz - s.hz) / float(sampleRate) / (s.glide * perMs);
    if (s.fade > 0) v.decay = std::exp(-1 / (s.fade * perMs)), v.release = samples(kRelease);
    else v.slope = 1 / (s.length * perMs);
    v.tone = s.tone * loud, v.noise = s.noise * loud;
    v.flips = s.flips;
    // The same noise every time. In bursts of 14 to 65 ms the start value matters: with some, the noise happens
    // to work against the tone and takes more than 1 dB from it. The test measures this one.
    v.random = 0x6C078965u * count_;
    total_ = std::max(total_, v.end);
  }
}

float CueStream::next(float& loudest) {
  constexpr float kTurn = 6.2831853f;
  float sum = 0;
  loudest = 0;
  for (uint32_t i = 0; i < count_; i++) {
    Voice& v = voices_[i];
    if (position_ < v.begin || position_ >= v.end) continue;
    const uint32_t age = position_ - v.begin, left = v.end - position_;
    float e = v.envelope;
    if (age < v.rise) e *= float(age) / float(v.rise);
    if (left < v.release) e *= float(left) / float(v.release);
    loudest = std::max(loudest, e);
    if (v.tone > 0) sum += e * v.tone * std::sin(kTurn * v.phase);
    if (v.noise > 0) {
      // Noise of constant strength and random sign: as bright as wanted, and its fade is exact.
      v.random ^= v.random << 13, v.random ^= v.random >> 17, v.random ^= v.random << 5;
      if ((v.random >> 24) < v.flips) v.sign = -v.sign;
      sum += e * v.noise * v.sign;
    }
    v.phase += v.step;
    if (v.phase >= 1) v.phase -= 1;
    if (position_ < v.glideEnd) v.step += v.sink;
    v.envelope = v.envelope * v.decay - v.slope;
  }
  position_++;
  return sum;
}

static int16_t clip(float v) { return int16_t(std::lround(std::clamp(v, -32768.0f, 32767.0f))); }

size_t CueStream::render(int16_t* out, size_t count) {
  size_t n = 0;
  float unused;
  while (n < count && !done()) out[n++] = clip(next(unused));
  return n;
}

void CueStream::mix(int16_t* stream, size_t count) {
  for (size_t i = 0; i < count && !done(); i++) {
    float loudest;
    const float s = next(loudest);
    stream[i] = clip(float(stream[i]) * (1 - dip_ * loudest) + s);
  }
}

}  // namespace sound
