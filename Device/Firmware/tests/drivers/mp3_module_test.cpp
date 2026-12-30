// The connection point for an optional MP3 encoder (spec 6.8), with the stand-in from tests/fixtures.
#include "tests/check.h"
#include "tests/fixtures/mp3_encoder/stand_in.cpp"

namespace {
struct Run {
  platform::Mp3Job job;
  uint32_t given = 0;
  size_t written = 0;
  int last = 0;
  explicit Run(uint32_t samples) {
    job.samples = samples;
    job.read = [this](int16_t* to, int n) { return std::fill_n(to, n, int16_t(0)), given += uint32_t(n), n; };
    job.write = [this](const uint8_t* d, size_t n) {
      CHECK(d[0] == 0xFF && d[1] == 0xF3);
      written += n;
      return true;
    };
    job.progress = [this](int percent) {
      CHECK(percent >= last);
      last = percent;
      return true;
    };
  }
};
}  // namespace

TEST(REQ_ENC_1_a_standard_build_has_no_encoder) { CHECK(!platform::hasMp3Encoder()); }
TEST(REQ_ENC_3_whole_recording_in_and_frames_out) {
  Run r(16000);
  CHECK(platform::encodeMp3(r.job) == platform::Mp3Result::Done);
  CHECK_EQ(r.given, 16000u);
  CHECK_EQ(r.written, size_t(28 * 144));               // 16,000 samples need 27.8 frames
  CHECK_EQ(r.last, 100);
}
TEST(REQ_ENC_3_cancel_ends_at_once) {
  Run r(16000);
  r.job.progress = [](int percent) { return percent < 50; };
  CHECK(platform::encodeMp3(r.job) == platform::Mp3Result::Cancelled);
  CHECK(r.given < 9000);
}
TEST(REQ_ENC_5_unreadable_recording_and_full_card_are_failures) {
  Run a(16000), b(16000);
  a.job.read = [](int16_t*, int) { return -1; };
  b.job.write = [](const uint8_t*, size_t) { return false; };
  CHECK(platform::encodeMp3(a.job) == platform::Mp3Result::Failed);
  CHECK(platform::encodeMp3(b.job) == platform::Mp3Result::Failed);
}
