// MP3 copies in the background, with the stand-in encoder on a simulated card (REQ-REC-9, REQ-ENC-3 to 5).
#include "boards/sim/board.h"
#include "services/compact.h"
#include "tests/check.h"
#include "tests/device/kit.h"

namespace {
using platform::Mp3Job;
using platform::Mp3Result;

// Frames of silence, like tests/fixtures/mp3_encoder, but with a rate of its own to reach several pieces.
struct Fake {
  std::atomic<int> calls{0};
  std::atomic<bool> fail{false};
  size_t frame = 144;
  std::function<void()> onCall;
  Mp3Result operator()(const Mp3Job& job) {
    calls++;
    if (onCall) onCall();
    std::vector<uint8_t> out(frame, 0);
    out[0] = 0xFF, out[1] = 0xF3;
    int16_t in[576];
    for (uint32_t done = 0; done < job.samples;) {
      const int n = job.read(in, int(std::min<uint32_t>(576, job.samples - done)));
      if (n <= 0 || fail) return Mp3Result::Failed;
      done += uint32_t(n);
      if (!job.write(out.data(), out.size())) return Mp3Result::Failed;
      if (!job.progress(int(uint64_t(done) * 100 / job.samples))) return Mp3Result::Cancelled;
    }
    return Mp3Result::Done;
  }
};
// Runs `body` as the application of a simulated Recorder whose card holds three notes of invented sound.
struct Bench {
  platform::Board& board;
  Fake& fake;
  std::unique_ptr<services::Library> library = services::makeLibrary(board);
  std::atomic<bool> may{true};
  services::Compact compact{board, *library, [this](const Mp3Job& j) { return fake(j); }, [this] { return may.load(); }};
  bool idle() {
    for (int i = 0; i < 3000 && compact.working(); i++) board.tasks().sleep(20);
    return !compact.working();
  }
  model::Note note(uint32_t n) { model::Note x; CHECK(library->find(n, x)); return x; }
  size_t copy(uint32_t n) { const auto r = library->read(n, services::Part::Compact); return r ? r->size() : 0; }
};
sim::Image with(Fake& fake, const std::function<void(Bench&)>& body, sim::Image image = kit::card(kit::notes(3))) {
  bool done = false;
  sim::Device d([&](platform::Board& board) {
    {
      auto b = std::make_shared<Bench>(board, fake);
      board.keep(b);
      CHECK_EQ(b->library->open(), services::CardState::Ready);
      b->compact.start();
      body(*b);
      b->library->close();
    }
    done = true;
    board.power().sleep(0);
  });
  d.card_.image = std::move(image);
  d.setUtc(kit::kNow);
  d.powerOn();
  CHECK(d.until([&] { return d.asleep(); }, 600000));
  CHECK(done);
  return d.card_.image;
}
}  // namespace

TEST(REQ_REC_9_a_copy_is_made_and_listed_and_only_once) {
  Fake f;
  with(f, [&](Bench& b) {
    CHECK(!b.note(3).compact);
    CHECK(b.compact.want(3));
    CHECK(b.idle());
    CHECK(b.note(3).compact);
    CHECK_EQ(b.copy(3), size_t((b.note(3).samples + 575) / 576 * 144));
    CHECK(b.compact.want(3) && b.idle());
    CHECK_EQ(f.calls.load(), 1);                       // asking again costs nothing
  });
}
TEST(REQ_REC_9_a_long_copy_is_written_in_pieces) {
  Fake f;
  f.frame = 5000;                                      // several megabytes from a short recording
  const sim::Image after = with(f, [&](Bench& b) {
    CHECK(b.compact.want(1) && b.idle());
    CHECK_EQ(b.copy(1), size_t((b.note(1).samples + 575) / 576 * 5000));
  });
  with(f, [&](Bench& b) { CHECK(b.note(1).compact); }, after);   // and is there after a restart
}
TEST(REQ_ENC_5_a_failure_leaves_the_recording_and_is_not_repeated) {
  Fake f;
  f.fail = true;
  with(f, [&](Bench& b) {
    CHECK(b.compact.want(2) && b.idle());
    CHECK(!b.note(2).compact);
    CHECK_EQ(b.copy(2), size_t(0));
    CHECK(b.library->read(2, services::Part::Audio) != nullptr);
    CHECK(!b.compact.want(2));                         // so that the original is sent instead
  });
}
TEST(REQ_ENC_3_a_recording_comes_first_and_a_deletion_ends_it) {
  Fake f;
  with(f, [&](Bench& b) {
    f.onCall = [&] { b.may = false; };
    CHECK(b.compact.want(2));
    b.board.tasks().sleep(3000);
    CHECK_EQ(b.copy(2), size_t(0));
    CHECK(b.compact.working());                        // waits for its turn
    f.onCall = {}, b.may = true;
    CHECK(b.idle() && b.note(2).compact);
    f.onCall = [&] { b.compact.forget(1); };
    CHECK(b.compact.want(1) && b.idle());
    CHECK(!b.note(1).compact);
    CHECK(b.library->remove(1) == services::Removal::Done);
  });
}
TEST(REQ_ENC_1_without_an_encoder_nothing_is_promised) {
  Fake f;
  with(f, [&](Bench& b) {
    services::Compact none(b.board, *b.library, {}, [] { return true; });
    none.start();
    CHECK(!none.want(1) && !none.working());
  });
}
