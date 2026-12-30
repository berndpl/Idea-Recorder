// Encodes a generated tone with the encoder of external/mp3_encoder on this computer, decodes the result with the
// project's own decoder and compares. Shows that the encoder and its connection work; the speed on the board needs a board.
#include <cmath>
#include <cstdio>
#include <vector>

#include "platform/mp3_encoder.h"
extern "C" {
#include "third_party/minimp3/minimp3.h"
}

int main(int, char** argv) {
  constexpr int kRate = 16000, kSeconds = 5, kTone = 440;
  constexpr double kTurn = 2 * 3.14159265358979 * kTone / kRate;
  std::vector<uint8_t> mp3;
  platform::Mp3Job job;
  job.samples = kRate * kSeconds;
  uint32_t given = 0;
  int percent = 0;
  job.read = [&](int16_t* to, int count) {
    int n = 0;
    for (; n < count && given < job.samples; n++, given++) to[n] = int16_t(8000 * std::sin(kTurn * given));
    return n;
  };
  job.write = [&](const uint8_t* data, size_t size) { mp3.insert(mp3.end(), data, data + size); return true; };
  job.progress = [&](int p) { percent = p; return true; };
  if (platform::encodeMp3(job) != platform::Mp3Result::Done) return std::puts("FAIL the encoder reports an error"), 1;
  if (FILE* f = std::fopen(argv[1], "wb")) std::fwrite(mp3.data(), 1, mp3.size(), f), std::fclose(f);

  static mp3dec_t decoder;
  mp3dec_init(&decoder);
  std::vector<int16_t> pcm;
  bool right = true;
  for (size_t at = 0; at < mp3.size();) {
    int16_t out[MINIMP3_MAX_SAMPLES_PER_FRAME];
    mp3dec_frame_info_t info;
    const int n = mp3dec_decode_frame(&decoder, mp3.data() + at, int(mp3.size() - at), out, &info);
    if (!info.frame_bytes) break;
    at += size_t(info.frame_bytes);
    if (n) right = right && info.hz == kRate && info.channels == 1, pcm.insert(pcm.end(), out, out + n);
  }
  // How much of the sound is the tone: 1 for a pure one. The first and last 0.2 s are the encoder's own.
  double a = 0, b = 0, all = 0;
  size_t count = 0;
  for (size_t i = kRate / 5; i + kRate / 5 < pcm.size(); i++, count++) a += pcm[i] * std::sin(kTurn * double(i)), b += pcm[i] * std::cos(kTurn * double(i)), all += double(pcm[i]) * pcm[i];
  const double share = all > 0 ? 2 * (a * a + b * b) / (all * double(count)) : 0, seconds = double(pcm.size()) / kRate;
  std::printf("%zu bytes, %.1f %% of the original; %.2f s; %.1f %% of the sound is the tone\n", mp3.size(), 100.0 * double(mp3.size()) / (2.0 * job.samples), seconds, 100 * share);
  const bool ok = right && percent == 100 && std::fabs(seconds - kSeconds) < 0.2 && share > 0.95;
  std::puts(ok ? "ok   the encoder works on this computer" : all > 0 ? "FAIL this is not the tone" : "FAIL the copy is silent (expected with the stand-in, which only writes silence)");
  return ok ? 0 : 1;
}
