#include "services/radio.h"

#include <algorithm>
#include <cstring>
#include <string>

#include "core/radio/stations.h"
#include "platform/build.h"
#include "third_party/minimp3/minimp3.h"

namespace services {
namespace {
constexpr size_t kNetBuffer = 4 * 1024;
constexpr int64_t kStallMs = 15'000;              // silence of the server that counts as a cut
constexpr int kReconnects = 3;                    // in a row without any sound between them
constexpr int kJunkLimit = 64 * 1024;             // bytes without a single MP3 frame: not a music stream
}  // namespace

struct Decoder {
  mp3dec_t state;
  mp3d_sample_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
};

Radio::Radio(platform::Board& board, RadioHost& host)
    : b_(board), host_(host), transport_(board), ring_(static_cast<uint8_t*>(board.allocate(kRing))), net_(static_cast<uint8_t*>(board.allocate(kNetBuffer))),
      signal_(board.tasks().signal()), decoder_(std::make_unique<Decoder>()) {
  if (net_) client_ = std::make_unique<net::Client>(transport_, net_, kNetBuffer, [this] { return halted(); });
  pcm_.reserve(1152 * 3 + 8);                     // one frame of 8 kHz sound becomes three times as long
}
Radio::~Radio() = default;

void Radio::start() {
  b_.tasks().start("radio", platform::Priority::Normal, kStack, [this] {
    std::string url;
    for (;;) next(url) ? run(url) : void(signal_->wait(60'000));
  });
}

void Radio::play(int station) { station_ = station, active_ = true, changes_++, signal_->set(); }
void Radio::stop() { station_ = -1, changes_++, signal_->set(); }

bool Radio::next(std::string& url) {
  if (!halted()) return false;
  served_ = changes_;
  const int s = station_;
  if (s < 0 || s >= radio::kStations || !client_ || !ring_) {
    active_ = false;
    if (s >= 0) tell(RadioState::Failed);
    else tell(RadioState::Stopped);
    return false;
  }
  url = radio::kStation[s].url;
  return true;
}

void Radio::tell(RadioState s) {
  const bool titled = icy_.changed();
  if (state_ == s && !titled) return;
  state_ = s;
  host_.radio(s, icy_.title());
}

net::Fault Radio::connect(const std::string& address) {
  net::Url u;
  net::Request r;
  net::Reply reply;
  if (!net::parseUrl(address, u)) return net::Fault::Broken;
  r.host = u.host, r.port = u.port, r.target = u.target, r.encrypted = u.encrypted;
  r.headers = {{"Icy-MetaData", "1"}, {"Accept", "audio/mpeg"}};
  r.redirects = 4, r.replyMs = 10'000;            // stations spread listeners over several servers
  const net::Fault f = client_->open(r, reply);
  if (f != net::Fault::None) return f;
  const std::string type = net::lower(reply.header("content-type"));
  const int gap = radio::interval(reply.header("icy-metaint"));
  if (reply.status != 200 || gap < 0 || !(type.empty() || type.starts_with("audio/mpeg") || type.starts_with("audio/mp3"))) return net::Fault::Broken;
  icy_ = radio::Icy(uint32_t(gap));
  from_ = to_ = 0, junk_ = 0;
  mp3dec_init(&decoder_->state);
  return net::Fault::None;
}

net::Fault Radio::fill(int64_t limitMs) {
  if (from_ && kRing - to_ < kNetBuffer) std::memmove(ring_, ring_ + from_, to_ - from_), to_ -= from_, from_ = 0;
  if (kRing - to_ < kNetBuffer) return net::Fault::None;
  size_t got = 0;
  const net::Fault f = client_->read(ring_ + to_, kNetBuffer, limitMs, got);
  to_ += icy_.feed(ring_ + to_, got);
  return f == net::Fault::None && client_->ended() ? net::Fault::Cut : f;
}

Radio::Turn Radio::decode() {
  mp3dec_frame_info_t info{};
  const int samples = mp3dec_decode_frame(&decoder_->state, ring_ + from_, int(std::min(to_ - from_, size_t(32 * 1024))), decoder_->pcm, &info);
  from_ += size_t(info.frame_bytes);
  if (samples <= 0) {
    junk_ += info.frame_bytes;
    return info.frame_bytes == 0 ? Turn::Ended : junk_ > kJunkLimit ? Turn::NotMusic : Turn::Going;
  }
  junk_ = 0;
  icy_.heard(icy_.passed() - (to_ - from_));
  if (!resampler_.begin(info.hz, info.channels)) return Turn::NotMusic;
  pcm_.clear();
  resampler_.feed(decoder_->pcm, size_t(samples), pcm_);
  gain_.set(loudness_ * (host_.cueing() ? 0.5f : 1.0f));
  gain_.apply(pcm_.data(), pcm_.size());
  host_.mix(pcm_.data(), pcm_.size());
  if (!open_) open_ = b_.audio().openOutput(radio::kOutputRate);
  if (!open_ || b_.audio().write(pcm_.data(), pcm_.size()) != pcm_.size()) return Turn::NoSound;
  return Turn::Going;
}

void Radio::run(const std::string& url) {
  RadioState end = RadioState::Stopped;
  icy_ = radio::Icy();
  int tries = 0;
  size_t startAt = kStartAt;
  while (!halted()) {
    tell(RadioState::Connecting);
    const net::Fault f = connect(url);
    if (halted()) break;
    // A wrong answer will not get better, and neither will a server that never played anything.
    if (f != net::Fault::None && (tries == 0 || f == net::Fault::Broken || tries >= kReconnects)) { end = RadioState::StationUnavailable; break; }
    tries++;
    bool full = false, cut = f != net::Fault::None;
    if (cut) b_.tasks().sleep(1000);
    else tell(RadioState::Buffering);
    int64_t heard = b_.clock().ms();              // when the last bytes came
    int64_t told = heard;
    uint64_t came = 0;
    size_t least = SIZE_MAX;
    Turn turn = Turn::Going;
    while (!halted() && turn == Turn::Going) {
      if (!cut && to_ - from_ < kKeep) {
        const size_t before = to_ - from_;
        // While playing, the output sets the pace: only look whether something came.
        const net::Fault g = fill(full ? 5 : 200);
        if (g == net::Fault::Cancelled) break;
        if (to_ - from_ != before) heard = b_.clock().ms();
        cut = g != net::Fault::None || b_.clock().ms() - heard > kStallMs;
      }
      const size_t have = to_ - from_;
      if constexpr (platform::developmentBuild()) {  // how well the network keeps up, for tests on a real board
        least = std::min(least, have);
        if (const int64_t t = b_.clock().ms(); t - told >= 5000) {
          b_.log("[RadioBuffer] kb=" + std::to_string(have / 1024) + " least=" + std::to_string(least / 1024) +
                 " kbit=" + std::to_string((icy_.passed() - came) * 8 / uint64_t(t - told)));
          told = t, came = icy_.passed(), least = SIZE_MAX;
        }
      }
      if (!full && (have >= startAt || cut)) full = true;
      if (!full) continue;
      if (have < kFrame && !cut) {
        // Playing again after 3 s each time would only stutter: a weak network needs a longer reserve.
        full = false, startAt = std::min(startAt * 2, kMostStartAt);
        b_.log("[Radio] ran dry, collecting " + std::to_string(startAt / 1024) + " KB");
        tell(RadioState::Buffering);
        continue;
      }
      turn = decode();
      if (turn == Turn::Going && !junk_) tell(RadioState::Playing), tries = 1;
      if (turn == Turn::Ended && !cut) turn = Turn::Going, full = false;  // waits for the rest of a frame
    }
    client_->close();
    if (turn == Turn::NoSound) { end = RadioState::Failed; break; }
    if (turn == Turn::NotMusic) { end = RadioState::StationUnavailable; break; }
  }
  client_->close();
  if (open_) b_.audio().closeOutput(), open_ = false;
  if (halted()) return;                           // next() tells what follows
  active_ = false;
  tell(end);
}

}  // namespace services
