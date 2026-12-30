// The background worker against a provider inside the test, on simulated time.
#include "core/json/view.h"
#include "core/online/models.h"
#include "services/online.h"
#include "tests/check.h"
#include "tests/support/online_board.h"
#include "tests/support/online_library.h"

using model::TextState;
using online::Problem;
using services::OnlineEvent;
using services::Part;

namespace {
std::string http(int status, const std::string& body) {
  return "HTTP/1.1 " + std::to_string(status) + " X\r\nContent-Type: application/json\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
}
std::string error(int status, const char* code) { return http(status, std::string("{\"error\":{\"message\":\"m\",\"type\":\"t\",\"param\":null,\"code\":\"") + code + "\"}}"); }

// Reads the seconds marked in the uploaded WAV; false if it is not one complete file.
bool marks(const std::string& body, std::string& words) {
  const size_t at = body.find("RIFF");
  if (at == std::string::npos) return false;
  const auto le = [&](size_t o) { uint32_t v = 0; for (size_t i = 4; i-- > 0;) v = v << 8 | uint8_t(body[at + o + i]); return v; };
  const uint32_t bytes = le(40);
  if (le(4) != bytes + 36 || body.compare(at + 44 + bytes, 4, "\r\n--") != 0) return false;
  const auto sample = [&](uint32_t i) { return int16_t(uint16_t(uint8_t(body[at + 44 + i * 2]) | uint8_t(body[at + 45 + i * 2]) << 8)); };
  for (uint32_t i = 0; i + 24 <= bytes / 2; i++) {
    if (sample(i) != 20000 && sample(i) != -20000) continue;
    uint32_t second = 0;
    for (uint32_t k = 0; k < 24; k++) second |= uint32_t(sample(i + k) > 0) << k;
    words += (words.empty() ? "s" : " s") + std::to_string(second), i += 23;
  }
  return true;
}
std::string allMarks(uint32_t seconds) {
  std::string s;
  for (uint32_t i = 0; i < seconds; i++) s += (i ? " s" : "s") + std::to_string(i);
  return s;
}
std::string answer(const std::string& text) {
  return http(200, "{\"status\":\"completed\",\"output\":[{\"type\":\"message\",\"content\":[{\"type\":\"output_text\",\"text\":" + json::quote(text) + "}]}],\"usage\":{\"input_tokens\":10,\"output_tokens\":10}}");
}
const char kGood[] = R"({"title":"T","topic":"t","takeaways":[],"mindMapCenter":"c","mindMapBranches":[],"visualMark":null,"actions":{"category":"idea","tasks":[],"groceries":[],"places":[],"writing":null,"meeting":null},"reflection":null})";

struct Rig : services::OnlineHost {
  standin::Board board;
  standin::Library library;
  model::Consent yes = model::Consent::Yes;
  std::string secret = "sk-invented";
  bool wifi = true, canJoin = true, allow = true;
  int64_t idle = 1'000'000;
  std::vector<OnlineEvent> events;
  int uploads = 0, texts = 0;
  std::function<std::string(int)> transcription;  // by number of the upload; empty: the normal reply
  std::function<std::string(int)> textReply;
  services::Online online{board, library, *this};

  Rig() {
    board.network.server = [this](const standin::Seen& q) {
      standin::Script s;
      CHECK_EQ(q.host, std::string(online::kProviderHost));
      CHECK(q.encrypted);
      CHECK(q.head.find("Authorization: Bearer " + secret) != std::string::npos);
      if (q.head.starts_with(std::string("GET /v1/models/") + online::kTranscribeModel + " ")) return s.reply = textReply ? textReply(0) : http(200, "{}"), s;
      if (q.head.starts_with("POST /v1/responses")) {
        texts++;
        s.reply = textReply ? textReply(texts) : std::string();
        if (s.reply.empty()) s.reply = q.body.find("\"formatted\"") != std::string::npos ? answer("{\"markdown\":\"# M\"}") : answer(kGood);
        return s;
      }
      CHECK(q.head.starts_with("POST /v1/audio/transcriptions "));
      uploads++;
      s.reply = transcription ? transcription(uploads) : std::string();
      if (s.reply.empty()) {
        std::string words;
        CHECK(marks(q.body, words));
        s.reply = http(200, "{\"text\":" + json::quote(words) + ",\"languages\":[{\"code\":\"de\"}]}");
      }
      if (s.reply == "silent server") s.reply.clear(), s.closes = false;
      return s;
    };
  }
  model::Consent consent() override { return yes; }
  std::string apiKey() override { return secret; }
  model::Language language() override { return model::Language::German; }
  std::string perspective() override { return "classic"; }
  bool joined() override { return wifi; }
  bool connect() override { return wifi = canJoin; }
  bool allowed() override { return allow; }
  int64_t idleMs() override { return idle; }
  void event(const OnlineEvent& e) override { events.push_back(e); }

  void run(int64_t ms) {
    const int64_t end = board.time.now + ms;
    while (board.time.now < end) board.time.now += std::min(std::max<int64_t>(online.step(), 0), std::max<int64_t>(end - board.time.now, 0));
  }
  bool saw(OnlineEvent::Kind k, Problem p = Problem::None) const {
    for (const auto& e : events) if (e.kind == k && e.problem == p) return true;
    return false;
  }
  bool contacted() const { return !board.network.seen.empty(); }
  model::Note& note(uint32_t n) { return library.notes.at(n); }
};
}  // namespace

TEST(AC_ONL_1_success_stores_transcript_before_insights) {
  Rig r;
  r.library.add(1, 20);
  r.online.recorded(1);
  r.run(1000);
  CHECK_EQ(r.library.text(1), allMarks(20));
  CHECK_EQ(r.note(1).text, TextState::Done);
  CHECK(r.note(1).insights && r.note(1).formatted);
  CHECK_EQ(r.note(1).title, std::string("T"));
  CHECK_EQ(r.library.text(1, Part::Formatted), std::string("# M"));
  CHECK_EQ(r.note(1).formattedCost, uint32_t((10 * online::kTextInputPrice + 10 * online::kTextOutputPrice) * 1000 + 0.5));  // billionths
  std::vector<std::string> files;
  for (const auto& j : r.library.journal) if (!j.starts_with("row")) files.push_back(j);
  CHECK(files == std::vector<std::string>({"text 1", "insights 1", "formatted 1"}));
  CHECK(r.saw(OnlineEvent::Transcribing) && r.saw(OnlineEvent::TranscriptReady) && r.saw(OnlineEvent::Summarizing));
  CHECK(r.events.back().kind == OnlineEvent::Finished);
  CHECK_EQ(r.uploads, 1);                         // AC-ONL-8: one upload, never a second for voices
  const std::string& body = r.board.network.seen[0].body;
  CHECK(body.find(std::string("name=\"model\"\r\n\r\n") + online::kTranscribeModel + "\r\n") != std::string::npos);
  CHECK(body.find("name=\"languages[]\"\r\n\r\nde\r\n") < body.find("name=\"languages[]\"\r\n\r\nen\r\n"));
  CHECK(body.find("name=\"languages[]\"\r\n\r\nja\r\n") != std::string::npos);
  r.run(3'600'000);
  CHECK_EQ(r.uploads, 1);
  CHECK_EQ(r.texts, 2);
}
TEST(AC_ONL_1_silence_is_final) {
  Rig r;
  r.library.add(1, 5);
  r.transcription = [](int) { return http(200, "{\"text\":\" \"}"); };
  r.online.recorded(1);
  r.run(7'200'000);
  CHECK_EQ(r.note(1).text, TextState::NoSpeech);
  CHECK(r.saw(OnlineEvent::NoSpeech));
  CHECK_EQ(r.uploads, 1);
  CHECK_EQ(r.texts, 0);
}
TEST(AC_ONL_1_temporary_failures_keep_the_note_waiting) {
  struct Case { std::string reply; Problem problem; };
  for (const Case& c : {Case{error(429, "slow_down"), Problem::Busy}, Case{error(429, "insufficient_quota"), Problem::NoCredit}, Case{error(500, "x"), Problem::Busy},
                        Case{"silent server", Problem::Busy}, Case{"HTTP/1.1 200 OK\r\nContent-Length: 50\r\n\r\n{\"te", Problem::Offline},
                        Case{http(200, "{\"text\":7}"), Problem::Broken}, Case{http(200, std::string(100'000, ' ')), Problem::Broken}}) {
    Rig r;
    r.library.add(1, 5);
    r.transcription = [&](int n) { return n == 1 ? c.reply : ""; };
    r.online.recorded(1);
    r.online.step();
    CHECK(r.saw(OnlineEvent::Failed, c.problem));
    CHECK_EQ(r.note(1).text, TextState::Waiting);
    CHECK_EQ(int(r.note(1).attempts), 1);
    CHECK(r.library.text(1).empty());
    const int64_t from = r.board.time.now;
    r.run(119'000);
    CHECK_EQ(r.uploads, 1);
    r.run(121'000 + from - r.board.time.now + 1000);
    CHECK_EQ(r.uploads, 2);
    CHECK_EQ(r.note(1).text, TextState::Done);
  }
}
TEST(AC_ONL_1_rejected_key_stops_everything_until_a_new_key) {
  Rig r;
  r.library.add(1, 5), r.library.add(2, 5);
  r.transcription = [](int n) { return n == 1 ? error(401, "invalid_api_key") : ""; };
  r.online.recorded(2);
  r.run(86'400'000);
  CHECK_EQ(r.uploads, 1);
  CHECK(r.saw(OnlineEvent::Failed, Problem::KeyRejected));
  CHECK_EQ(r.note(2).text, TextState::Waiting);
  services::Online next(r.board, r.library, r);   // sleep restarts the program
  next.wake();
  for (int i = 0; i < 5; i++) r.board.time.now += next.step();
  CHECK_EQ(r.uploads, 1);
  r.secret = "sk-other";
  next.keySaved();
  for (int i = 0; i < 20; i++) r.board.time.now += next.step();
  CHECK_EQ(r.uploads, 3);
  CHECK_EQ(r.note(1).text, TextState::Done);
}
TEST(AC_ONL_2_retry_times_in_the_worker) {
  Rig r;
  r.library.add(1, 1);
  std::vector<int64_t> at;
  r.transcription = [&](int) { return at.push_back(r.board.time.now / 1000), error(500, "x"); };
  r.online.recorded(1);
  r.run(3 * 3'600'000);
  CHECK(at.size() >= 7);
  const int minutes[] = {2, 4, 8, 16, 30, 30};
  for (size_t i = 0; i < 6 && i + 1 < at.size(); i++) {
    const int64_t late = at[i + 1] - at[i] - minutes[i] * 60;
    CHECK(late >= 0 && late <= 5);
  }
}
TEST(AC_ONL_2_newest_first_with_a_minute_between_and_success_releases) {
  Rig r;
  for (uint32_t n = 1; n <= 4; n++) r.library.add(n, 1);
  std::vector<int64_t> at;
  std::string order;
  r.transcription = [&](int n) { return at.push_back(r.board.time.now), order += std::to_string(r.online.current()), n <= 3 ? error(500, "x") : ""; };
  r.idle = 0;
  r.run(30'000);
  CHECK(!r.contacted());                          // the user is busy
  r.idle = 10'000;
  r.run(600'000);
  // 4 and 3 fail, 4 is due again after 2 minutes and fails, now for 4 minutes. 3 succeeds one minute later
  // and releases 4, which is therefore next, long before its own time.
  CHECK_EQ(order, std::string("4343421"));
  for (size_t i = 1; i < at.size(); i++) CHECK(at[i] - at[i - 1] >= 59'000);
}
TEST(AC_ONL_2_no_network_pauses_five_minutes) {
  Rig r;
  r.library.add(1, 1);
  r.wifi = r.canJoin = false;
  r.run(1000);
  CHECK(r.saw(OnlineEvent::Failed, Problem::Offline));
  CHECK_EQ(int(r.note(1).attempts), 0);
  const size_t before = r.events.size();
  r.canJoin = true;
  r.run(290'000);
  CHECK_EQ(r.events.size(), before);
  r.run(75'000);
  CHECK_EQ(r.note(1).text, TextState::Done);
}
TEST(AC_ONL_2_budget_per_waking_period) {
  Rig r;
  for (uint32_t n = 1; n <= 9; n++) r.library.add(n, 1);
  r.board.network.bytesPerSecond = 640;           // each upload takes about 50 s
  r.online.wake();
  r.run(3'600'000);
  CHECK(r.uploads >= 3 && r.uploads <= 5);
  CHECK(!r.online.wantsAwake());
}
TEST(AC_ONL_5_long_note_in_parts_nothing_missing_or_doubled) {
  Rig r;
  r.library.add(1, 14 * 60);
  r.board.network.bytesPerSecond = 2'000'000;
  r.online.recorded(1);
  r.run(1000);
  CHECK_EQ(r.uploads, 5);
  CHECK_EQ(r.library.text(1), allMarks(14 * 60));
  for (const auto& [name, data] : r.library.blobs) CHECK(data.empty());
  CHECK_EQ(r.library.open_readers, 0);
}
TEST(AC_ONL_6_cut_in_each_part_pays_no_part_twice) {
  for (int cutPart = 1; cutPart <= 4; cutPart++) {
    Rig r;
    r.library.add(1, 10 * 60);
    r.board.network.bytesPerSecond = 2'000'000;
    int started = 0;
    r.board.network.cut = [&](const standin::Seen& q) { return q.head.find("/audio/") != std::string::npos && ++started == cutPart ? size_t(1'000'000) : SIZE_MAX; };
    r.online.recorded(1);
    r.online.step();
    const bool failed = cutPart <= 4 && r.saw(OnlineEvent::Failed, Problem::Offline);
    if (!failed) { CHECK(cutPart == 4); continue; }  // 10 minutes are 3 or 4 parts
    CHECK(r.library.text(1).empty());
    CHECK_EQ(r.note(1).text, TextState::Waiting);
    CHECK_EQ(r.uploads, cutPart - 1);
    services::Online next(r.board, r.library, r);  // also over a sleep
    r.board.time.now += 130'000;
    next.wake();
    next.step();
    CHECK_EQ(r.library.text(1), allMarks(600));
    CHECK_EQ(started, r.uploads + 1);
  }
}
TEST(AC_ONL_7_manual_retry_goes_first_and_is_not_repeated) {
  Rig r;
  r.library.add(1, 1).text = TextState::NoSpeech;
  r.library.add(2, 1).text = TextState::Failed;
  r.library.add(3, 1);
  r.idle = 0;
  r.transcription = [](int) { return http(200, "{\"text\":\"\"}"); };
  r.online.transcribe(1);
  r.run(600'000);
  CHECK_EQ(r.uploads, 1);
  CHECK_EQ(r.note(1).text, TextState::NoSpeech);
  r.transcription = [](int) { return error(500, "x"); };
  r.online.transcribe(2);
  r.run(3'600'000);
  CHECK_EQ(r.uploads, 2);
  CHECK_EQ(r.note(2).text, TextState::Failed);
  r.transcription = nullptr;
  r.online.transcribe(1);
  r.run(1000);
  CHECK_EQ(r.note(1).text, TextState::Done);
  CHECK_EQ(r.library.text(1), std::string("s0"));
}
TEST(AC_ONL_8_line_breaks_are_kept) {
  Rig r;
  r.library.add(1, 30);
  r.transcription = [](int) { return http(200, "{\"text\":\"Hello.\\nYes?\\nFine.\"}"); };
  r.online.recorded(1);
  r.run(1000);
  CHECK_EQ(r.library.text(1), std::string("Hello.\nYes?\nFine."));
}
TEST(AC_ONL_9_model_gone_is_permanent) {
  Rig r;
  r.library.add(1, 1);
  r.transcription = [](int) { return error(404, "model_not_found"); };
  r.online.recorded(1);
  r.run(86'400'000);
  CHECK_EQ(r.uploads, 1);
  CHECK_EQ(r.note(1).text, TextState::Failed);
  CHECK(r.saw(OnlineEvent::Failed, Problem::ModelGone));
  r.transcription = nullptr;
  r.textReply = [](int) { return error(404, "model_not_found"); };
  r.online.transcribe(1);
  r.run(86'400'000);
  CHECK_EQ(r.note(1).text, TextState::Done);
  CHECK_EQ(r.texts, 1);                           // the text stays, insights are not asked for again
}
// A provider whose transcripts are Japanese. The replies say which language was found; empty: the reply has no such field.
static const char kJapanese[] = "灯台の扉をもう一度緑に塗り直して、みんなを港に招待するのはどうだろう。";
static void speaks(Rig& r, const std::string& code, std::vector<std::string>& bodies) {
  auto before = r.board.network.server;
  r.board.network.server = [before, &bodies](const standin::Seen& q) { if (q.head.starts_with("POST /v1/responses")) bodies.push_back(q.body); return before(q); };
  r.textReply = [code, &bodies](int) {
    if (bodies.back().find("\"translated\"") != std::string::npos) return answer("{\"markdown\":\"Das Leuchtturmtor wieder streichen.\"}");
    if (bodies.back().find("\"formatted\"") != std::string::npos) return answer("{\"markdown\":\"# M\"}");
    // Like the real one, it keeps to the language it reads.
    const bool translated = bodies.back().find("Leuchtturmtor") != std::string::npos;
    std::string s = code.empty() ? std::string(kGood) : "{\"language\":\"" + (translated ? "de" : code) + "\"," + (kGood + 1);
    if (translated) s.replace(s.find("\"T\""), 3, "\"Das Tor\"");
    return answer(s);
  };
}
TEST(ONL_a_note_in_another_language_is_translated_and_keeps_its_original) {
  Rig r;
  std::vector<std::string> bodies;
  speaks(r, "ja", bodies);
  r.library.add(1, 20);
  r.transcription = [](int) { return http(200, std::string("{\"text\":\"") + kJapanese + "\"}"); };
  r.online.recorded(1);
  r.run(1000);
  CHECK_EQ(r.library.text(1), std::string(kJapanese));
  CHECK_EQ(r.library.text(1, Part::Formatted), std::string("Das Leuchtturmtor wieder streichen."));
  CHECK_EQ(r.note(1).language, std::string("ja"));
  CHECK(r.note(1).translation == model::Translation::Done);
  CHECK_EQ(r.note(1).preview, std::string("Das Leuchtturmtor wieder streichen."));
  CHECK_EQ(r.note(1).title, std::string("Das Tor"));   // made from the translation
  CHECK_EQ(r.texts, 3);
  CHECK(bodies[0].find("otherwise write in German") != std::string::npos && bodies[1].find("Write in German") != std::string::npos);
  r.online.wake(), r.run(86'400'000);
  CHECK_EQ(r.texts, 3);
}
TEST(ONL_german_english_and_unknown_notes_are_not_translated) {
  for (const std::string code : {"de", "en", "EN-gb", "und", "nonsense", ""}) {
    Rig r;
    std::vector<std::string> bodies;
    speaks(r, code, bodies);
    r.library.add(1, 20);
    r.online.recorded(1);
    r.run(86'400'000);
    CHECK_EQ(r.library.text(1, Part::Formatted), std::string("# M"));
    CHECK(r.note(1).translation == model::Translation::None);
    CHECK_EQ(r.note(1).preview, allMarks(20));
    CHECK_EQ(r.texts, 2);
  }
}
TEST(ONL_an_older_note_in_other_characters_is_translated_once) {
  for (const std::string code : {"ja", "und", ""}) {   // also if the answer does not name the language: it must end
    Rig r;
    std::vector<std::string> bodies;
    speaks(r, code, bodies);
    auto& n = r.library.add(1, 20);
    n.text = TextState::Done, n.insights = n.formatted = true, n.title = "灯台の扉", n.preview = kJapanese;
    auto& german = r.library.add(2, 20);
    german.text = TextState::Done, german.insights = german.formatted = true, german.preview = "Ein Brief an 田中 über den Garten";
    r.library.texts[{1, int(Part::Text)}] = kJapanese, r.library.texts[{1, int(Part::Formatted)}] = "# 灯台";
    r.online.wake(), r.run(86'400'000);
    CHECK_EQ(r.uploads, 0);
    CHECK_EQ(r.note(1).title, std::string(code == "ja" ? "Das Tor" : "T"));
    CHECK_EQ(r.texts, code == "ja" ? 3 : 1);
    CHECK(r.note(1).translation == (code == "ja" ? model::Translation::Done : model::Translation::None));
    CHECK(r.note(2).title.empty());
  }
}
TEST(ONL_a_translated_text_whose_title_is_not_gets_one) {   // power lost in between, or translated by the first version that could
  Rig r;
  std::vector<std::string> bodies;
  speaks(r, "ja", bodies);
  auto& n = r.library.add(1, 20);
  n.text = TextState::Done, n.insights = n.formatted = true, n.title = "灯台の扉", n.language = "ja", n.translation = model::Translation::Text;
  r.library.texts[{1, int(Part::Text)}] = kJapanese, r.library.texts[{1, int(Part::Formatted)}] = "Das Leuchtturmtor wieder streichen.";
  r.online.wake(), r.run(86'400'000);
  CHECK_EQ(r.note(1).title, std::string("Das Tor"));
  CHECK_EQ(r.note(1).language, std::string("ja"));
  CHECK(r.note(1).translation == model::Translation::Done);
  CHECK_EQ(r.texts, 1);
}
TEST(ONL_an_interrupted_or_impossible_translation) {
  Rig r;                                          // the first attempt fails: later only what is missing is asked for again
  std::vector<std::string> bodies;
  speaks(r, "ja", bodies);
  const auto good = r.textReply;
  r.textReply = [&, good](int i) { return i == 2 ? http(503, "") : good(i); };
  r.library.add(1, 20);
  r.transcription = [](int) { return http(200, std::string("{\"text\":\"") + kJapanese + "\"}"); };
  r.online.recorded(1);
  r.run(1000);
  CHECK(r.note(1).translation == model::Translation::None && r.note(1).language == "ja");
  r.online.wake(), r.run(3'600'000);
  CHECK(r.note(1).translation == model::Translation::Done);
  CHECK_EQ(r.texts, 4);

  Rig l;                                          // longer than what one request takes: the original stays, nothing repeats
  std::vector<std::string> more;
  speaks(l, "ja", more);
  std::string text;
  while (text.size() <= 24'000) text += kJapanese;
  l.transcription = [&](int) { return http(200, "{\"text\":\"" + text + "\"}"); };
  l.library.add(1, 20);
  l.online.recorded(1);
  l.run(86'400'000);
  CHECK(l.note(1).translation == model::Translation::TooLong && l.note(1).preview.starts_with("灯台"));
  CHECK_EQ(l.texts, 1);
}
TEST(ONL_10_long_text_is_not_formatted_and_marked) {
  for (const size_t size : {size_t(24'000), size_t(24'001)}) {
    Rig r;
    r.library.add(1, 1);
    std::string text;
    while (text.size() + 2 <= size) text += "\xC3\xA4";
    if (text.size() < size) text += "x";
    r.transcription = [&](int) { return http(200, "{\"text\":\"" + text + "\"}"); };
    r.online.recorded(1);
    r.run(3'600'000);
    CHECK_EQ(r.texts, size > 24'000 ? 1 : 2);
    CHECK(r.note(1).formatted);
    CHECK_EQ(r.library.text(1, Part::Formatted).empty(), size > 24'000);
    CHECK_EQ(r.note(1).formattedCost == 0, size > 24'000);  // nothing sent, nothing paid
  }
}
TEST(ONL_unusable_insights_are_not_paid_for_forever) {
  Rig r;
  r.library.add(1, 1);
  r.textReply = [](int) { return answer("{}"); };
  r.online.recorded(1);
  for (int day = 0; day < 10; day++) r.online.wake(), r.run(86'400'000);
  CHECK_EQ(r.texts, 5);
  CHECK_EQ(r.note(1).text, TextState::Done);
}
TEST(AC_PRV_1_no_connection_without_consent) {
  for (const auto c : {model::Consent::No, model::Consent::Unasked}) {
    Rig r;
    r.yes = c;
    for (uint32_t n = 1; n <= 12; n++) r.library.add(n, 5);
    r.online.recorded(12), r.online.transcribe(3);
    for (int i = 0; i < 8; i++) r.online.wake(), r.run(3 * 3'600'000);
    CHECK(!r.contacted());
    CHECK(r.events.empty());
    r.online.checkKey();                          // asked for: allowed, and sends nothing of a note
    r.run(1000);
    CHECK(r.saw(OnlineEvent::KeyChecked));
    CHECK_EQ(r.board.network.seen.size(), size_t(1));
    CHECK(r.board.network.seen[0].body.empty());
  }
  Rig r;
  r.secret.clear(), r.library.add(1, 5), r.online.recorded(1), r.run(3'600'000);
  CHECK(!r.contacted());
}
TEST(AC_PRV_2_stop_at_every_moment_of_the_work) {
  for (const int reason : {0, 1, 2}) for (int64_t at = 500; at < 16'000; at += 700) {
    Rig r;
    r.library.add(1, 60);
    r.board.network.bytesPerSecond = 400'000;
    int64_t stopped = 0;
    const auto look = [&] {
      if (stopped || r.board.time.now < at) return;
      stopped = r.board.time.now;
      if (reason == 0) r.yes = model::Consent::No;
      if (reason == 1) r.allow = false;
      if (reason == 2) r.library.hidden.insert(1), r.online.forget(1);
    };
    r.board.network.onByte = look;
    const auto old = r.board.network.server;
    r.board.network.server = [&](const standin::Seen& q) { look(); return old(q); };
    r.online.recorded(1);
    r.online.step();
    if (!stopped) continue;
    CHECK(r.board.time.now - stopped < 5000);
    CHECK_EQ(r.library.open_readers, 0);
    const size_t before = r.board.network.seen.size();
    r.run(3'600'000);
    CHECK_EQ(r.board.network.seen.size(), before);
    CHECK(r.note(1).text != TextState::Running);
    CHECK_EQ(r.library.text(1).empty(), r.note(1).text != TextState::Done);
    r.yes = model::Consent::Yes, r.allow = true, r.library.hidden.clear();
    r.online.wake(), r.online.changed();
    r.run(200'000);
    CHECK_EQ(r.library.text(1), allMarks(60));
  }
}
TEST(ONL_parts_of_a_deleted_note_are_erased) {
  Rig r;
  r.library.add(1, 600);
  r.transcription = [](int n) { return n == 2 ? error(500, "x") : ""; };
  r.online.recorded(1);
  r.online.step();
  bool any = false;
  for (const auto& b : r.library.blobs) any |= !b.second.empty();
  CHECK(any);
  r.library.remove(1, nullptr);
  r.online.forget(1);
  r.online.step();
  for (const auto& b : r.library.blobs) CHECK(b.second.empty());
}
TEST(ONL_new_recording_overtakes_an_old_long_one) {
  Rig r;
  r.library.add(1, 900);
  r.transcription = [&](int n) { return n == 1 ? r.library.add(2, 1), r.online.recorded(2), "" : ""; };
  r.run(400'000);
  std::string order;
  for (const auto& e : r.events) if (e.kind == OnlineEvent::TranscriptReady) order += std::to_string(e.number);
  CHECK_EQ(order, std::string("21"));
  CHECK_EQ(r.library.text(1), allMarks(900));
}
TEST(ONL_card_problems_lose_nothing) {
  Rig r;
  r.library.add(1, 1), r.library.sounds[1] = standin::Sound::Damaged;
  r.library.add(2, 1);
  r.library.refuseText = true;
  r.online.recorded(1), r.online.recorded(2);
  r.run(30'000);
  CHECK_EQ(r.note(1).text, TextState::Failed);
  CHECK_EQ(r.note(2).text, TextState::Waiting);
  CHECK(r.saw(OnlineEvent::Failed, Problem::NotStored));
  r.library.refuseText = false;
  r.library.card = services::CardState::Missing;
  const size_t before = r.board.network.seen.size();
  r.run(600'000);
  CHECK_EQ(r.board.network.seen.size(), before);
  r.library.card = services::CardState::Ready;
  r.run(130'000);
  CHECK_EQ(r.note(2).text, TextState::Done);
}
TEST(ONL_text_stored_before_a_power_cut_is_not_paid_again) {
  Rig r;
  r.library.add(1, 1).text = TextState::Running;
  r.library.texts[{1, int(Part::Text)}] = "Kept words.";
  r.run(100'000);
  CHECK_EQ(r.uploads, 0);
  CHECK_EQ(r.note(1).text, TextState::Done);
  CHECK_EQ(r.note(1).preview, std::string("Kept words."));
}
