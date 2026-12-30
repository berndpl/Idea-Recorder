#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/radio/stations.h"
#include "services/radio.h"
#include "tests/check.h"
#include "tests/support/online_board.h"

using services::RadioState;

namespace {
std::string tone() {                              // made by the command in tests/online/run.py
  std::string s;
  const std::string file = __FILE__;
  if (FILE* f = std::fopen((file.substr(0, file.rfind("online_unit")) + "online/tone-440hz.mp3").c_str(), "rb")) {
    char b[4096];
    for (size_t n; (n = std::fread(b, 1, sizeof b, f)) > 0;) s.append(b, n);
    std::fclose(f);
  }
  return s;
}
// Titles between the sound, as a radio server sends them.
std::string icy(const std::string& sound, size_t gap, const std::vector<std::string>& titles) {
  std::string out;
  for (size_t at = 0, i = 0; at < sound.size(); at += gap, i++) {
    out += sound.substr(at, gap);
    if (at + gap > sound.size()) break;
    std::string t = i < titles.size() ? "StreamTitle='" + titles[i] + "';StreamUrl='';" : "";
    t.resize((t.size() + 15) / 16 * 16);
    out += char(t.size() / 16) + t;
  }
  return out;
}
struct Rig : services::RadioHost {
  standin::Board board;
  std::vector<RadioState> states;
  std::string title;
  int mixed = 0;
  size_t cueFrom = 0, cueTo = 0;                    // samples between which a cue sounds
  std::function<void(RadioState)> on;
  services::Radio radio_{board, *this};
  void radio(RadioState s, const std::string& t) override {
    if (states.empty() || states.back() != s) states.push_back(s);
    title = t;
    if (on) on(s);
  }
  bool cueing() override { return board.sound.heard.size() >= cueFrom && board.sound.heard.size() < cueTo; }
  size_t limit = SIZE_MAX;                          // samples after which the listener stops
  void mix(int16_t*, size_t) override { if (mixed++; board.sound.heard.size() > limit) radio_.stop(); }
  void play(int station = 1) {
    radio_.play(station);
    std::string url;
    while (radio_.next(url)) radio_.run(url);
  }
};
// Strength of one frequency, 1 for a full-scale sine.
float strength(const std::vector<int16_t>& s, float hz, size_t from, size_t count) {
  double a = 0, b = 0;
  for (size_t i = 0; i < count; i++) a += s[from + i] * std::cos(2 * M_PI * hz * double(i) / 24000), b += s[from + i] * std::sin(2 * M_PI * hz * double(i) / 24000);
  return float(std::sqrt(a * a + b * b) * 2 / double(count) / 32768);
}
std::vector<int16_t> sine(int rate, float hz, int channels) {
  std::vector<int16_t> s;
  for (int i = 0; i < rate; i++) for (int c = 0; c < channels; c++) s.push_back(int16_t(16000 * std::sin(2 * M_PI * hz * i / rate)));
  return s;
}
}  // namespace

TEST(radio_titles_are_taken_out_of_the_sound) {
  std::string sound;
  for (int i = 0; i < 5000; i++) sound += char(i * 7);
  const std::string mixed = icy(sound, 1000, {"One", "", "It's 'two'; ok", "Caf\xE9"});
  for (const size_t step : {size_t(1), size_t(13), size_t(999), size_t(9999)}) {
    radio::Icy x(1000);
    std::string out;
    std::vector<std::string> titles;
    for (size_t at = 0; at < mixed.size(); at += step) {
      std::string part = mixed.substr(at, step);
      out.append(part, 0, x.feed(reinterpret_cast<uint8_t*>(part.data()), part.size()));
      x.heard(out.size());
      if (x.changed()) titles.push_back(x.title());
    }
    CHECK(out == sound);
    CHECK_EQ(titles.back(), std::string("Caf\xC3\xA9"));
    if (step < 1000) CHECK_EQ(titles.front(), std::string("One"));
  }
  // Heard later than it arrived: the title changes with the sound.
  radio::Icy late(1000);
  std::string all = mixed;
  late.feed(reinterpret_cast<uint8_t*>(all.data()), 2500);
  CHECK_EQ(late.title(), std::string("One"));
  std::string more = icy(sound, 1000, {"One", "Two"});
  radio::Icy two(1000);
  const size_t n = two.feed(reinterpret_cast<uint8_t*>(more.data()), more.size());
  CHECK_EQ(n, sound.size());
  two.heard(1999);
  CHECK_EQ(two.title(), std::string("One"));
  two.heard(2000);
  CHECK_EQ(two.title(), std::string("Two"));
  CHECK_EQ(radio::clean(" a\n\x01" "b\xC2\x85 "), std::string("ab"));
  CHECK(radio::clean(std::string(900, 'x')).size() <= 200);
  CHECK(radio::interval("16000") == 16000 && radio::interval("") == 0 && radio::interval("-1") == -1 && radio::interval("5") == -1 && radio::interval("9999999") == -1);
}
TEST(radio_resampling_keeps_tones_and_adds_none) {
  for (const int rate : {8000, 22050, 32000, 44100, 48000}) for (const int channels : {1, 2}) {
    radio::Resampler r;
    std::vector<int16_t> out;
    CHECK(r.begin(rate, channels));
    const auto in = sine(rate, 1000, channels);
    for (size_t at = 0; at < in.size() / size_t(channels); at += 500) r.feed(in.data() + at * size_t(channels), std::min(size_t(500), in.size() / size_t(channels) - at), out);
    CHECK(out.size() >= 23'990 && out.size() <= 24'010);
    const float s = strength(out, 1000, 2400, 19200);
    CHECK(s > 0.47f && s < 0.50f);
  }
  radio::Resampler r;
  std::vector<int16_t> out;
  r.begin(48000, 1);
  const auto high = sine(48000, 16000, 1);        // would come back as 8 kHz
  r.feed(high.data(), high.size(), out);
  CHECK(strength(out, 8000, 2400, 19200) < 0.005f);
  CHECK(!r.begin(96000, 2) && !r.begin(44100, 3));
}
TEST(radio_dip_has_no_click) {
  radio::Gain g;
  std::vector<int16_t> s(2400, 10000);
  g.set(0.5f), g.apply(s.data(), s.size());
  CHECK_EQ(int(s.back()), 5000);
  for (size_t i = 1; i < s.size(); i++) CHECK(std::abs(s[i] - s[i - 1]) <= 25);
}
TEST(radio_plays_a_stream_with_titles) {
  Rig r;
  std::string sound;
  for (int i = 0; i < 6; i++) sound += tone();
  CHECK(sound.size() > 90'000);
  r.board.network.server = [&](const standin::Seen& q) {
    standin::Script s;
    if (q.host == "st02.sslstream.dlf.de") s.reply = "HTTP/1.0 302 Found\r\nLocation: https://node.test/live\r\n\r\n";
    else s.reply = "ICY 200 OK\r\nContent-Type: audio/mpeg\r\nicy-metaint: 8000\r\n\r\n" + icy(sound, 8000, {"Song A", "Song B"}), s.chunk = 1400, s.closes = false;
    CHECK(q.head.find("Icy-MetaData: 1") != std::string::npos);
    return s;
  };
  r.on = [&](RadioState s) { if (s == RadioState::Playing && r.board.sound.heard.size() > 5 * 24000) r.radio_.stop(); };
  r.board.time.now = 0;
  r.cueFrom = 3 * 24000, r.cueTo = 4 * 24000;
  r.play();
  CHECK(r.states.size() >= 3 && r.states[0] == RadioState::Connecting && r.states[1] == RadioState::Buffering && r.states[2] == RadioState::Playing);
  CHECK_EQ(r.title, std::string("Song B"));
  CHECK(r.board.sound.heard.size() > 5 * 24000);
  // ffmpeg measures a peak of -21.5 dB (0.084) in the tone, which plays at half loudness. It is repeated every second, where
  // its phase jumps; so short pieces are measured, and the few with a jump are left out by taking the median.
  std::vector<float> wanted, other;
  for (size_t at = 24000; at + 2400 <= 5 * 24000; at += 2400) wanted.push_back(strength(r.board.sound.heard, 440, at, 2400)), other.push_back(strength(r.board.sound.heard, 1000, at, 2400));
  std::sort(wanted.begin(), wanted.end()), std::sort(other.begin(), other.end());
  CHECK(std::fabs(wanted[wanted.size() / 2] - 0.042f) < 0.002f);
  CHECK(other[other.size() / 2] < 0.001f);
  CHECK(r.mixed > 0);

  // Under a cue, in the fourth second, the same music is half as loud, and as loud as before afterwards (spec 3.9).
  const auto middle = [&](size_t second) {
    std::vector<float> v;
    for (size_t at = second * 24000 + 1200; at + 2400 <= (second + 1) * 24000; at += 2400) v.push_back(strength(r.board.sound.heard, 440, at, 2400));
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
  };
  CHECK(std::fabs(middle(2) - 0.042f) < 0.002f && std::fabs(middle(3) - 0.021f) < 0.001f && std::fabs(middle(4) - 0.042f) < 0.002f);
}
TEST(radio_failures_have_the_right_words) {
  const auto end = [](const std::function<standin::Script(const standin::Seen&)>& server, bool reachable = true, bool sound = true) {
    Rig r;
    r.board.network.server = server, r.board.network.reachable = reachable, r.board.sound.works = sound;
    r.play();
    CHECK(!r.radio_.active());
    return r.states.back();
  };
  const auto reply = [](std::string s) { return [s](const standin::Seen&) { standin::Script x; x.reply = s; return x; }; };
  CHECK(end(reply("HTTP/1.1 404 No\r\n\r\n")) == RadioState::StationUnavailable);
  CHECK(end(nullptr, false) == RadioState::StationUnavailable);
  CHECK(end(reply("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\n<html>")) == RadioState::StationUnavailable);
  CHECK(end(reply("HTTP/1.1 302 F\r\nLocation: /again\r\n\r\n")) == RadioState::StationUnavailable);
  std::string noise;
  for (uint32_t i = 0, v = 1; i < 200'000; i++) v = v * 1664525 + 1013904223, noise += char(v >> 25);  // no byte 0xFF, so no frame
  CHECK(end(reply("HTTP/1.1 200 OK\r\n\r\n" + noise)) == RadioState::StationUnavailable);
  std::string sound;
  for (int i = 0; i < 4; i++) sound += tone();
  CHECK(end(reply("HTTP/1.1 200 OK\r\n\r\n" + sound), true, false) == RadioState::Failed);
}
TEST(radio_comes_back_after_a_cut_and_ends_after_a_stall) {
  Rig r;
  std::string sound;
  for (int i = 0; i < 4; i++) sound += tone();
  int connections = 0;
  r.board.network.server = [&](const standin::Seen&) {
    standin::Script s;
    if (++connections <= 2) s.reply = "HTTP/1.1 200 OK\r\n\r\n" + sound;
    else s.reply = "HTTP/1.1 503 X\r\n\r\n";
    s.closes = connections != 2;
    return s;
  };
  r.play();
  CHECK_EQ(connections, 3);
  CHECK(r.board.sound.heard.size() > 7 * 24000 && r.board.sound.heard.size() < 9 * 24000);
  CHECK(r.states.back() == RadioState::StationUnavailable);
}
TEST(radio_tries_three_times_to_come_back) {
  Rig r;
  int connections = 0;
  r.board.network.server = [&](const standin::Seen&) {
    standin::Script s;
    if (++connections == 1) s.reply = "HTTP/1.1 200 OK\r\n\r\n" + tone() + tone() + tone() + tone();
    return s;                                        // later: closed without a word
  };
  r.play();
  CHECK_EQ(connections, 4);
  CHECK(r.states.back() == RadioState::StationUnavailable);
}
TEST(radio_waits_15_s_for_a_silent_server) {
  Rig r;
  r.board.network.server = [&](const standin::Seen&) {
    standin::Script s;
    s.reply = r.board.network.seen.size() == 1 ? "HTTP/1.1 200 OK\r\n\r\nabc" : "HTTP/1.1 503 X\r\n\r\n";
    s.closes = r.board.network.seen.size() > 1;
    return s;
  };
  r.play();
  CHECK(r.board.network.seen.size() >= 2);
  const int64_t waited = r.board.network.seen[1].at - r.board.network.seen[0].at;
  CHECK(waited > 15000 && waited < 15900);
}
TEST(REQ_RAD_a_silent_server_shows_buffering_and_not_the_last_title) {
  for (size_t more : {size_t(0), size_t(700), size_t(1500), size_t(3000)}) {   // the sound ends anywhere in a frame
    Rig r;
    std::string sound;
    for (int i = 0; i < 4; i++) sound += tone();
    r.board.network.server = [&](const standin::Seen&) {
      standin::Script s;
      s.reply = r.board.network.seen.size() == 1 ? "HTTP/1.1 200 OK\r\n\r\n" + sound + tone().substr(0, more) : "HTTP/1.1 503 X\r\n\r\n";
      s.closes = r.board.network.seen.size() > 1;
      return s;
    };
    r.play();
    const auto playing = std::find(r.states.begin(), r.states.end(), RadioState::Playing);
    CHECK(playing != r.states.end() && playing + 1 != r.states.end() && playing[1] == RadioState::Buffering);
  }
}
TEST(radio_plays_on_when_short_waits_return_at_once) {
  Rig r;
  std::string sound;
  for (int i = 0; i < 6; i++) sound += tone();
  int connections = 0;
  r.board.network.tick = 10;
  r.board.network.server = [&](const standin::Seen&) {
    standin::Script s;
    s.reply = ++connections == 1 ? "HTTP/1.1 200 OK\r\n\r\n" + sound : "HTTP/1.1 503 X\r\n\r\n";
    s.chunk = 1400;
    return s;
  };
  r.play();
  // All of the sound in one connection; the second attempt follows only after the server's end.
  const double seconds = double(sound.size()) * 8 / 128'000, heard = double(r.board.sound.heard.size()) / 24'000;
  CHECK_EQ(connections, 2);
  CHECK(std::fabs(heard - seconds) < 0.06);       // two frames
}
TEST(radio_keeps_the_reserve_a_station_sends_and_survives_a_pause) {
  // As measured: 5 s of sound at once, then as much as is played. Then the network is gone for a while.
  const auto play = [](int64_t gone) {
    Rig r;
    std::string sound;
    while (sound.size() < 60 * 16'000) sound += tone();
    r.board.network.server = [&, gone](const standin::Seen&) {
      standin::Script s;
      s.reply = "HTTP/1.1 200 OK\r\n\r\n" + sound, s.chunk = 1400, s.closes = false;
      // Nothing at all arrives during the pause; what it held back comes at once afterwards.
      s.sent = [gone](int64_t t) { return t > 20'000 && t < 20'000 + gone ? size_t(0) : size_t(80'000 + 16 * t); };
      return s;
    };
    int dry = 0;
    r.board.time.now = 0;
    r.limit = 45 * 24000;
    r.play();
    for (const auto& l : r.board.lines) dry += l.starts_with("[Radio] ran dry");
    return dry;
  };
  CHECK_EQ(play(0), 0);
  CHECK_EQ(play(4'500), 0);                       // the old buffer held under 4 s
  CHECK_EQ(play(8'000), 1);                       // and longer than the reserve: one pause, not a stutter
}
TEST(radio_collects_more_each_time_it_runs_dry) {
  Rig r;
  std::string sound;
  while (sound.size() < 60 * 16'000) sound += tone();
  r.board.network.server = [&](const standin::Seen&) {
    standin::Script s;
    s.reply = "HTTP/1.1 200 OK\r\n\r\n" + sound, s.chunk = 1400, s.closes = false;
    s.sent = [](int64_t t) { return size_t(24'000 + 12 * t); };  // three quarters of what playing needs
    return s;
  };
  r.limit = 40 * 24000;
  r.play();
  int dry = 0;
  for (const auto& l : r.board.lines) dry += l.starts_with("[Radio] ran dry");
  CHECK(dry >= 1 && dry <= 3);                    // with 1.5 s each time it was about 7
}
TEST(radio_damaged_sound_does_no_harm) {
  std::string good;
  for (int i = 0; i < 3; i++) good += tone();
  uint32_t seed = 11;
  for (int round = 0; round < 60; round++) {
    Rig r;
    std::string s = good;
    for (int k = 0; k < 1 + round * 20; k++) seed = seed * 1664525 + 1013904223, s[(seed >> 8) % s.size()] = char(seed >> 24);
    int n = 0;
    r.board.network.server = [&](const standin::Seen&) { standin::Script x; x.reply = n++ ? "HTTP/1.1 404 N\r\n\r\n" : "HTTP/1.1 200 OK\r\nicy-metaint: 300\r\n\r\n" + s; return x; };
    r.play(round % radio::kStations);
    CHECK(!r.radio_.active());
  }
}
TEST(radio_station_list) {
  net::Url u;
  for (const auto& s : radio::kStation) CHECK(*s.name && net::parseUrl(s.url, u));
}
