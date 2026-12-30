// Order, pacing and retry times; cutting; JSON; requests and replies.
#include "core/model/insights_json.h"
#include "core/json/view.h"
#include "core/online/models.h"
#include "core/online/provider.h"
#include "core/online/retry.h"
#include "tests/check.h"
#include "tests/support/online_library.h"

using namespace online;
using model::TextState;

static model::Note row(uint32_t n, TextState t, int64_t retryAt = 0) {
  model::Note r;
  r.number = n, r.text = t, r.retryAt = retryAt;
  return r;
}
static bool never() { return false; }

TEST(AC_ONL_2_delays_are_2_4_8_16_30_minutes) {
  model::Note n = row(1, TextState::Waiting);
  int64_t now = 1'900'000'000;
  for (const int minutes : {2, 4, 8, 16, 30, 30, 30}) {
    failed(n, now);
    CHECK_EQ(n.retryAt - now, int64_t(minutes) * 60);
    CHECK(!due(n, n.retryAt - 1));
    CHECK(due(n, n.retryAt));
    now = n.retryAt;
  }
  for (int i = 0; i < 400; i++) failed(n, now);
  CHECK(n.attempts != kGivenUp);
  CHECK(due(row(1, TextState::Waiting, now + 9'000'000), now));  // written while the clock was wrong
}
TEST(AC_ONL_2_success_releases_others) {
  model::Note n = row(1, TextState::Waiting);
  failed(n, 1000);
  CHECK(release(n));
  CHECK(due(n, 1000));
  CHECK_EQ(int(n.attempts), 1);
  CHECK(!release(n));
}
TEST(AC_ONL_2_order_newest_recording_first_then_missing_insights) {
  Choice c(1000);
  CHECK(!c.offer(row(9, TextState::NoSpeech)));
  CHECK(!c.offer(row(8, TextState::Done)));
  CHECK(!c.offer(row(7, TextState::Done)));
  CHECK_EQ(c.note().number, 8u);
  CHECK(!c.offer(row(6, TextState::Waiting, 1060)));
  CHECK(!c.offer(row(5, TextState::Failed)));
  CHECK(c.offer(row(4, TextState::None)));
  CHECK_EQ(c.note().number, 4u);
  CHECK_EQ(c.next(), int64_t(1060));
}
TEST(AC_ONL_2_pacing) {
  Pacer p;
  p.wake(0);
  CHECK(!p.may(1000, 7999, false, true));
  CHECK(p.may(1000, 8000, false, true));
  CHECK(p.may(1000, 0, true, true));             // just recorded: at once
  p.started(1000), p.ended(3000);
  CHECK(!p.may(60'999, 60'000, false, true));
  CHECK(p.may(61'000, 60'000, false, true));
  p.noNetwork(61'000);
  CHECK(!p.may(360'999, 60'000, false, false));
  CHECK(!p.may(360'999, 60'000, true, false));
  CHECK(p.may(361'000, 60'000, false, false));
  p.noNetwork(361'000);
  p.wake(362'000);                         // a wake tries at once
  CHECK(p.may(362'000, 8'000, false, false));
}
TEST(AC_ONL_2_budget_three_minutes_and_more_for_long_notes) {
  Pacer p;
  p.wake(0);
  p.started(0), p.ended(100'000);
  CHECK_EQ(p.allowance(100'000, 1, false), int64_t(80'000));
  CHECK_EQ(p.allowance(100'000, 5, false), int64_t(180'000 + 4 * 90'000));
  p.started(160'000), p.ended(240'000);
  CHECK(!p.may(900'000, 900'000, false, true));
  CHECK_EQ(p.waitMs(900'000, 900'000, true), int64_t(-1));
  CHECK(p.may(900'000, 0, true, true));
}
TEST(AC_ONL_5_parts_cover_everything_at_quiet_points) {
  uint8_t buffer[4096];
  int open = 0;
  for (const uint32_t seconds : {1u, 240u, 241u, 12 * 60u, 14 * 60u, 19 * 60u, 21 * 60u, 3600u}) {
    standin::SoundReader r(seconds * 16000 + 7, standin::Sound::Speech, open);
    struct S : net::Source {
      services::Reader& r;
      explicit S(services::Reader& x) : r(x) {}
      uint32_t size() const override { return r.size(); }
      int read(uint32_t o, void* d, size_t n) override { return r.seek(o) ? r.read(d, n) : -1; }
    } s(r);
    Wave w;
    CHECK(readWave(s, w));
    CHECK_EQ(w.samples, seconds * 16000 + 7);
    uint32_t at = 0;
    int parts = 0;
    while (at < w.samples) {
      Span span;
      CHECK(nextPart(s, w, at, buffer, sizeof buffer, never, span));
      CHECK(span.from == at && span.count > 0);
      const bool last = at + span.count == w.samples;
      CHECK(span.count <= (last ? kWhole : kPart + kReach));
      if (!last) {
        CHECK(span.count >= kPart - kReach);
        const uint32_t in = (at + span.count) % 16000;  // inside the pause of a second, not at its edge
        CHECK(in > 11200 + 1000 && in < 15000);
      }
      at += span.count, parts++;
      if (!span.count) break;
    }
    CHECK_EQ(at, w.samples);
    CHECK(parts <= partsOf(w.samples) + 1 && parts >= partsOf(w.samples) - 1);
  }
}
TEST(REQ_ONL_2_cuts_at_180_s_or_within_15_s_of_it) {
  uint8_t buffer[4096];
  // Even noise but for one quiet half second. Returns where the first part ends.
  const auto cut = [&](double quiet) {
    struct S : net::Source {
      double quiet;
      explicit S(double q) : quiet(q) {}
      uint32_t size() const override { return 600 * kRate * 2; }
      int read(uint32_t o, void* d, size_t n) override {
        auto* out = static_cast<uint8_t*>(d);
        for (size_t i = 0; i < n; i++) {
          const uint32_t sample = (o + uint32_t(i)) / 2;
          const double t = double(sample) / kRate;
          const int16_t v = t >= quiet && t < quiet + 0.5 ? int16_t(0) : int16_t(1000);
          out[i] = uint8_t((o + i) % 2 ? v >> 8 : v & 255);
        }
        return int(n);
      }
    } s(quiet);
    Span span;
    CHECK(nextPart(s, {0, 600 * kRate}, 0, buffer, sizeof buffer, never, span));
    return double(span.count) / kRate;
  };
  const auto near = [](double a, double b) { return a > b - 0.3 && a < b + 0.3; };
  CHECK(cut(-1) > 179.95 && cut(-1) < 180.05);        // nothing quieter than the rest: in the middle
  CHECK(near(cut(165.2), 165.45) && near(cut(194.3), 194.55));
  CHECK(near(cut(164.2), 180) && near(cut(195.2), 180));   // too far away
}
TEST(split_reads_wav_strictly) {
  const auto parse = [](std::string s, Wave& w) { net::TextSource t(std::move(s)); return readWave(t, w); };
  Wave w;
  const std::string good = waveHeader(4) + std::string(8, 'x');
  CHECK(parse(good, w) && w.samples == 4 && w.offset == 44);
  CHECK(parse(waveHeader(400) + "abcd", w) && w.samples == 2);              // cut off by a power loss
  std::string list = good.substr(0, 36) + std::string("LIST\3\0\0\0abc\0", 12) + good.substr(36);
  CHECK(parse(list, w) && w.samples == 4 && w.offset == 56);
  for (const int at : {0, 8, 20, 22, 24, 34, 36}) { std::string b = good; b[size_t(at)] ^= 1; CHECK(!parse(b, w)); }
  uint32_t seed = 1;
  for (int i = 0; i < 20'000; i++) {
    std::string b = list.substr(0, seed % (list.size() + 1));
    for (int k = 0; k < 3 && !b.empty(); k++) seed = seed * 1664525 + 1013904223, b[(seed >> 8) % b.size()] = char(seed >> 24);
    if (parse(b, w)) CHECK(w.offset + w.samples * 2 <= b.size());
  }
}
TEST(split_joins_in_order) {
  CHECK_EQ(joinTexts({" One two. ", "", "Three\n"}), std::string("One two. Three"));
  CHECK_EQ(joinTexts({"これは。", "テスト"}), std::string("これは。テスト"));
  CHECK_EQ(joinTexts({"A: hello\nB: yes", "A: fine"}), std::string("A: hello\nB: yes A: fine"));
}

static bool isFalse(const json::View& v) { bool b = true; return v.truth(b) && !b; }

TEST(json_reads_strictly) {
  const auto ok = [](std::string_view s) { return bool(json::View::parse(s)); };
  for (const char* s : {"{}", " [1,-2.5e3,true,null,\"a\\u00e4\\ud83d\\ude00\"] ", "{\"a\":{\"b\":[]}}"}) CHECK(ok(s));
  for (const char* s : {"", "{", "[1,]", "{\"a\":1,}", "01", "1 2", "\"\n\"", "\"\xff\"", "{\"a\":1,\"a\":2}", "nul", "\"\\x\"", "-", "1."}) CHECK(!ok(s));
  CHECK(!ok(std::string(100'000, '[')));
  std::string t;
  CHECK(json::View::parse("{\"x\":\"a\\n\\ud83d\\ude00\\ud800\"}")["x"].text(t));
  CHECK_EQ(t, std::string("a\n\xF0\x9F\x98\x80\xEF\xBF\xBD"));
  CHECK_EQ(json::quote("a\"\\\n\x01\xff"), std::string("\"a\\\"\\\\\\n\\u0001\xEF\xBF\xBD\""));
}

static const char kInsights[] = R"({"title":"Boat trip","topic":"Sailing","takeaways":["Book early"],"mindMapCenter":"Boat","mindMapBranches":["Crew","Food"],
"visualMark":{"version":1,"metaphor":"sail","strokes":[{"width":3,"points":[20,20,100,150]}],"dots":[{"x":50,"y":50,"radius":4}]},
"actions":{"category":"places","tasks":[],"groceries":[{"title":"Bread","detail":""}],"places":[{"name":"Harbour","query":"harbour north"}],"writing":null,
"meeting":{"topic":"Crew","when":"","attendees":["Ada"],"agenda":[],"questions":["Who?"]}},
"reflection":{"opening":"A plan.","insight":"It is near.","question":"Who comes?","nextSteps":["Call"]}})";

static std::string answer(const std::string& text, const char* status = "completed", const char* type = "output_text") {
  return std::string("{\"status\":\"") + status + "\",\"incomplete_details\":{\"reason\":\"max_output_tokens\"},\"output\":[{\"type\":\"reasoning\",\"summary\":[]},"
         "{\"type\":\"message\",\"content\":[{\"type\":\"" + type + "\",\"text\":" + json::quote(text) + "}]}],\"usage\":{\"input_tokens\":2000,\"output_tokens\":1000}}";
}
TEST(insights_round_trip_in_the_form_of_the_app) {
  model::Insights in, again;
  CHECK(readInsightsReply(answer(kInsights), "decided-open", in) == Problem::None);
  CHECK(in.mark && in.actions && in.reflection);
  CHECK_EQ(in.actions->places.at(0).detail, std::string("harbour north"));
  CHECK_EQ(in.reflection->perspective, std::string("decided-open"));
  CHECK_EQ(in.madeBy, std::string(kInsightsModel));
  CHECK(std::abs(in.cost.value_or(0) - 0.0007) < 1e-9);
  const std::string s = model::toJson(in);
  again = model::insightsFromJson(s).value();
  CHECK_EQ(model::toJson(again), s);
  CHECK(s.find("\"writing\"") == std::string::npos);
  CHECK(json::View::parse(s)["visualMark"]["version"].kind() == json::Kind::Number);
}
TEST(insights_drop_a_bad_drawing_and_refuse_wrong_types) {
  const auto swap = [](std::string s, const char* a, const char* b) { const size_t at = s.find(a); CHECK(at != std::string::npos); return s.replace(at, std::strlen(a), b); };
  model::Insights in;
  for (const auto& [a, b] : std::vector<std::pair<const char*, const char*>>{{"[20,20,100,150]", "[20,20,100]"}, {"[20,20,100,150]", "[20,20,100,150,30]"},
       {"[20,20,100,150]", "[13,20,100,150]"}, {"[20,20,100,150]", "[20,20,100,187]"}, {"\"radius\":4", "\"radius\":8"}, {"\"x\":50", "\"x\":18"}, {"\"width\":3", "\"width\":4"}, {"\"sail\"", "\"\""}, {"\"sail\"", "\" \""}}) {
    CHECK(!model::insightsFromJson(swap(kInsights, a, b)).value().mark);
  }
  for (const auto& [a, b] : std::vector<std::pair<const char*, const char*>>{{"\"Boat trip\"", "7"}, {"[\"Book early\"]", "\"x\""}, {"[\"Book early\"]", "[1]"},
       {"\"places\",", "\"other\","}, {"\"Who comes?\"", "null"}, {"[\"Ada\"]", "null"}}) CHECK(!model::insightsFromJson(swap(kInsights, a, b)));
  uint32_t seed = 5;
  for (int i = 0; i < 20'000; i++) {               // damaged input: no crash, and whatever is read can be written
    std::string s = kInsights;
    for (int k = 0; k < 3; k++) seed = seed * 1664525 + 1013904223, s[(seed >> 8) % s.size()] = char(seed >> 24);
    if (const auto read = model::insightsFromJson(s)) CHECK(json::View::parse(model::toJson(*read)));
  }
}
TEST(AC_ONL_1_replies_are_classified) {
  using net::Fault;
  const auto error = [](const char* code, const char* type) { return std::string("{\"error\":{\"message\":\"m\",\"type\":\"") + type + "\",\"param\":null,\"code\":" + (*code ? json::quote(code) : "null") + "}}"; };
  CHECK(problemOf(Fault::None, 200, "") == Problem::None);
  CHECK(problemOf(Fault::None, 401, error("invalid_api_key", "invalid_request_error")) == Problem::KeyRejected);
  CHECK(problemOf(Fault::None, 429, error("rate_limit_exceeded", "requests")) == Problem::Busy);
  CHECK(problemOf(Fault::None, 429, error("slow_down", "rate_limit_error")) == Problem::Busy);
  CHECK(problemOf(Fault::None, 429, "") == Problem::Busy);
  for (const char* c : {"insufficient_quota", "credit_balance_exhausted", "project_spend_limit_exceeded", "organization_usage_limit_exceeded"}) CHECK(problemOf(Fault::None, 429, error(c, "x")) == Problem::NoCredit);
  CHECK(problemOf(Fault::None, 429, error("", "insufficient_quota")) == Problem::NoCredit);
  CHECK(problemOf(Fault::None, 500, "<html>") == Problem::Busy);
  CHECK(problemOf(Fault::None, 503, "") == Problem::Busy);
  CHECK(problemOf(Fault::None, 404, error("model_not_found", "x")) == Problem::ModelGone);
  CHECK(problemOf(Fault::None, 403, error("model_not_found", "x")) == Problem::ModelGone);
  CHECK(problemOf(Fault::None, 400, "") == Problem::Refused);
  CHECK(problemOf(Fault::Timeout, 0, "") == Problem::Busy);
  CHECK(problemOf(Fault::Cut, 200, "") == Problem::Offline);
  CHECK(problemOf(Fault::TooBig, 200, "") == Problem::Broken);
  model::Insights in;
  std::string md;
  double cost = 0;
  CHECK(readInsightsReply(answer(kInsights, "incomplete"), "", in) == Problem::Broken);
  CHECK(readInsightsReply(answer("no", "completed", "refusal"), "", in) == Problem::Refused);
  CHECK(readInsightsReply(answer("{}"), "", in) == Problem::Broken);
  CHECK(readFormatReply(answer("{\"markdown\":\" # A \"}"), md, cost) == Problem::None);
  CHECK_EQ(md, std::string("# A"));
  CHECK(std::abs(cost - (2000 * kTextInputPrice + 1000 * kTextOutputPrice) / 1e6) < 1e-12);
  CHECK(readFormatReply(answer("{\"markdown\":\"\"}"), md, cost) == Problem::Broken);
}
TEST(ONL_10_first_6000_bytes_on_a_character_boundary) {
  std::string t(5'999, 'a');
  t += "\xC3\xA4" "end";                          // the character lies across the limit
  std::string sent;
  const std::string body = insightsBody(t, "classic", model::Language::English);
  const json::View v = json::View::parse(body);
  CHECK(bool(v));
  v["input"].each([&](json::View i) { return i["content"].text(sent); });
  CHECK_EQ(sent.size(), size_t(5'999));
  CHECK(isFalse(v["store"]));
  std::string type;
  CHECK(v["text"]["format"]["type"].text(type) && type == "json_schema");
  CHECK(v["text"]["format"]["schema"]["properties"]["visualMark"].kind() == json::Kind::Object);
  CHECK(isFalse(json::View::parse(formatBody("x\"\n"))["store"]));
}
TEST(ONL_wordless) {
  for (const char* s : {"", " \n", "...", "\xE2\x80\xA6", "\xE3\x80\x82", "-"}) CHECK(wordless(s));
  for (const char* s : {"a", "7", "\xC3\xA4", "\xE3\x81\x82", "\xE6\x97\xA5"}) CHECK(!wordless(s));
}
