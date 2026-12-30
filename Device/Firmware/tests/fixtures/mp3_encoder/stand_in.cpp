// Written for this project's tests, no encoder: valid MP3 frames of silence with the right length.
// Frame layout from ISO/IEC 13818-3: MPEG-2 layer III, 32 kbit/s, 16 kHz, mono: 144 bytes for 576 samples.
#include <algorithm>
#include <cstring>

#include "platform/mp3_encoder.h"

platform::Mp3Result platform::encodeMp3(const Mp3Job& job) {
  if (job.sampleRate != 16000) return Mp3Result::Failed;
  int16_t in[576];
  uint8_t frame[144] = {0xFF, 0xF3, 0x48, 0xC0};             // the side information of zeros means silence
  for (uint32_t done = 0; done < job.samples;) {
    const int want = int(std::min<uint32_t>(576, job.samples - done));
    const int n = job.read(in, want);
    if (n <= 0) return Mp3Result::Failed;
    done += uint32_t(n);
    if (!job.write(frame, sizeof frame)) return Mp3Result::Failed;
    if (!job.progress(int(uint64_t(done) * 100 / job.samples))) return Mp3Result::Cancelled;
  }
  return Mp3Result::Done;
}
