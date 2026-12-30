#include "core/json/json.h"
#include "core/model/insights_json.h"
#include "core/model/networks.h"
#include "core/sync/extension.h"
#include "core/sync/http.h"
#include "tests/check.h"
#include "tests/support/fake_library.h"
#include "tests/support/fuzz.h"

namespace {
std::string times(const std::string& s, int n) { std::string o; while (n-- > 0) o += s; return o; }
timing::Zone zone(const std::string& s) { return timing::Zone::parse(s).value(); }
}  // namespace

// What Ideas really sends, printed by Apps/Ideas/tests/RecorderClockSmoke.swift.
TEST(REQ_IDE_2_the_zone_message_of_Ideas) {
  const auto w = ext::parseWrite("zone\nEurope/Berlin\n2030-01-02T12:00:00Z 60\n2030-03-31T01:00:00Z 120\n2030-10-27T01:00:00Z 60\n2031-03-30T01:00:00Z 120\n"
                                 "2031-10-26T01:00:00Z 60\n2032-03-28T01:00:00Z 120\n2032-10-31T01:00:00Z 60\n2033-03-27T01:00:00Z 120");
  CHECK(w.what == ext::Setting::Zone && w.valid && !w.remove);
  CHECK_EQ(w.zone.local(*timing::parseIsoUtc("2030-07-01T12:00:00Z")).hour, 14);
  CHECK(ext::parseWrite("time\n2030-01-02T12:00:00Z").valid);
}
TEST(AC_SET_8_clock_change_at_the_right_minute) {
  const auto z = zone("Example/North\n2030-01-01T00:00:00Z 60\n2030-03-31T01:00:00Z 120\n2030-10-27T01:00:00Z 60");
  const auto at = [&](const char* utc) { return z.local(*timing::parseIsoUtc(utc)); };
  CHECK(at("2030-03-31T00:59:59Z").hour == 1 && at("2030-03-31T00:59:59Z").minute == 59);
  CHECK(at("2030-03-31T01:00:00Z").hour == 3 && at("2030-10-27T00:59:59Z").hour == 2 && at("2030-10-27T01:00:00Z").hour == 2);
  CHECK(at("2029-12-31T23:30:00Z") == timing::civil(*timing::parseIsoUtc("2030-01-01T00:30:00Z")));   // before the first entry
  CHECK_EQ(at("2044-07-01T12:00:00Z").hour, 13);                                                     // after the last one
  CHECK_EQ(zone("West\n2030-01-01T00:00:00Z -720").local(*timing::parseIsoUtc("2030-01-01T06:00:00Z")).day, 31);
  CHECK_EQ(zone("East\n2030-01-01T00:00:00Z 840").local(*timing::parseIsoUtc("2030-01-01T11:00:00Z")).day, 2);
  CHECK(!timing::Zone::parse("E\n2030-01-01T00:00:00Z 841") && !timing::Zone::parse("E\n2030-01-01T00:00:00Z -721"));
  std::string eight = "Eight";
  for (int i = 0; i < 8; i++) eight += "\n203" + std::to_string(i) + "-01-01T00:00:00Z " + std::to_string(i * 60);
  CHECK(zone(eight).shifts.size() == 8 && zone(eight).pack() == eight);
  CHECK(!timing::Zone::parse(eight + "\n2039-01-01T00:00:00Z 0"));
}
TEST(X_ID_one_spelling_of_time) {
  for (int64_t t = 0; t < 8000000000; t += 86399 * 37) {
    CHECK_EQ(*timing::parseIsoUtc(timing::isoUtc(t)), t);
    CHECK_EQ(timing::civil(t).weekday, int((t / 86400 + 4) % 7));
  }
  CHECK_EQ(timing::isoUtc(2147483648), std::string("2038-01-19T03:14:08Z"));
  CHECK_EQ(timing::isoUtc(951782400), std::string("2000-02-29T00:00:00Z"));
  for (const char* bad : {"2030-02-29T00:00:00Z", "2030-1-01T00:00:00Z", "2030-01-01T24:00:00Z", "2030-01-01 00:00:00Z", "2030-01-01T00:00:00Z ", ""}) CHECK(!timing::parseIsoUtc(bad));
}

TEST(X_READ_1_json_is_strict_and_bounded) {
  for (const char* good : {"{}", " [1 , -0.5e+2, true,null] ", "\"\\u00fc\\ud83c\\udf31\"", "{\"a\":{\"b\":[]}}"}) CHECK(json::parse(good).has_value());
  for (const char* bad : {"", "{", "[1,]", "{\"a\":1,}", "{a:1}", "01", "1.", ".5", "+1", "1e", "nul", "\"\\x\"", "\"\n\"", "\"\\ud83c\"", "\"\\udf31\"", "[1] 2", "{\"a\":1,\"a\":2}", "\"\xff\"", "1e999", "NaN"})
    CHECK(!json::parse(bad));
  CHECK(json::parse(times("[", 12) + times("]", 12)) && !json::parse(times("[", 13) + times("]", 13)) && !json::parse(times("[", 100000)));
  CHECK(!json::parse("[" + times("1,", 5000) + "1]") && !json::parse("[1,2,3]", {.bytes = 6}));
  std::string out;
  json::Writer(out).object().member("a\"\n", "\x01\xff\xc3\xbc").member("n", std::vector<std::string>{"x", "y"}).member("d", 0.5).endObject();
  CHECK_EQ(out, std::string("{\"a\\\"\\n\":\"\\u0001\xef\xbf\xbd\xc3\xbc\",\"n\":[\"x\",\"y\"],\"d\":0.5}"));
}
TEST(X_READ_1_insights_survive_and_are_strict) {
  const auto full = support::FakeLibrary::insights("Title");
  const std::string text = model::toJson(full);
  CHECK_EQ(model::toJson(model::insightsFromJson(text).value()), text);
  model::Insights bare;
  CHECK_EQ(model::toJson(bare), std::string("{\"title\":\"\",\"topic\":\"\",\"mindMapCenter\":\"\",\"madeBy\":\"\",\"takeaways\":[],\"mindMapBranches\":[]}"));
  bool marked = false;
  const auto with = [&](std::string_view from, std::string_view to) {
    std::string s = text;
    const size_t at = s.find(from);
    CHECK(at != std::string::npos);
    const auto in = model::insightsFromJson(s.replace(at, from.size(), to));
    marked = in && in->mark;
    return in.has_value();
  };
  CHECK(with("\"version\":1", "\"version\":1.0") && marked);
  // A drawing outside its limits is lost alone.
  CHECK(with("\"version\":1", "\"version\":2") && !marked && with("\"width\":3", "\"width\":4") && !marked && with("\"radius\":4", "\"radius\":8") && !marked);
  CHECK(!with("\"title\":\"Title\"", "\"title\":7") && !with("\"title\":\"Title\",", "") && !with("0.0125", "\"0.0125\""));
  CHECK(!with("\"category\":\"tasks\"", "\"category\":\"other\"") && !with("\"places\"", "\"place\""));
  auto wrong = full;
  wrong.mark->strokes[0].points = {13, 20, 30, 40};
  CHECK(model::toJson(wrong).find("visualMark") == std::string::npos);     // rather no drawing than a refused page
}

TEST(X_READ_1_huge_insights_shrink_until_every_reader_takes_them) {
  model::Insights in = support::FakeLibrary::insights("Title");
  for (auto* list : {&in.takeaways, &in.branches, &in.reflection->nextSteps}) list->assign(24, times("\"", 1500));
  const std::string s = model::toJson(in);
  CHECK(s.size() > 2 * model::kInsightsBytes);
  const auto read = model::insightsFromJson(s);
  CHECK(read && read->takeaways.size() == 24 && model::toJson(*read).size() <= model::kInsightsBytes);
}

TEST(AC_SET_3_names_and_passwords) {
  const std::string emoji = times("\xf0\x9f\x8c\xb1", 8);
  for (const std::string& n : {std::string("a"), times("n", 32), emoji, std::string("<b>\"'&"), std::string(" x ")}) CHECK(model::validNetworkName(n));
  for (const std::string& n : {std::string(), times("n", 33), emoji + "a", std::string("a\nb"), std::string("\xff"), std::string("a\0b", 3)}) CHECK(!model::validNetworkName(n));
  for (size_t n : {0, 8, 63}) CHECK(model::validNetworkPassword(std::string(n, 'p')));
  for (size_t n : {1, 7, 64}) CHECK(!model::validNetworkPassword(std::string(n, 'p')));
  CHECK(ext::validKey("sk-" + times("a", 17)) && ext::validKey("sk-" + times("a", 197)));
  for (const std::string& k : {"sk-" + times("a", 16), "sk-" + times("a", 198), "pk-" + times("a", 30), "sk-" + times("a", 20) + "\n"}) CHECK(!ext::validKey(k));
}
TEST(REQ_SET_4_empty_password_keeps_the_old_one) {
  model::Networks n;
  CHECK(n.put("Net 1", "password1", true) && n.put("Net 1", "", false));
  CHECK_EQ(n.find("Net 1")->password, std::string("password1"));
  for (int i = 2; i <= 5; i++) CHECK(n.put("Net " + std::to_string(i), "password" + std::to_string(i), false));
  CHECK(n.check("Net 6", "") == model::NetworkCheck::Full && !n.put("Net 6", "", true) && n.check("Net 5", "other-pass") == model::NetworkCheck::Ok);
  n.used("Net 4");
  CHECK(n.all()[0].name == "Net 4" && n.all()[1].name == "Net 1");
  const auto back = model::Networks::unpack(n.pack());
  CHECK(back.all() == n.all() && n.remove("Net 3"));
  CHECK(n.pack().find("password3") == std::string::npos && n.pack().find("Net 3") == std::string::npos);   // REQ-SEC-3
  for (const std::string& bad : {std::string("x"), n.pack() + "z", n.pack().substr(0, n.pack().size() - 1)}) CHECK(model::Networks::unpack(bad).all().empty());
}

TEST(X_HTTP_header_limit_does_not_depend_on_the_pieces) {
  for (size_t size = http::kMaxHead - 6; size < http::kMaxHead + 8; size++) {
    std::string s = "GET / HTTP/1.1\r\nHost: a.local\r\nX: ";
    s += std::string(size - 4 - s.size(), 'y') + "\r\n\r\n";
    for (size_t piece : {size, size_t(7), size_t(1)}) {
      http::Reader r;
      auto state = http::Reader::State::More;
      for (size_t i = 0; i < s.size() && state == http::Reader::State::More; i += piece) state = r.feed(std::string_view(s).substr(i, piece));
      CHECK(size <= http::kMaxHead ? state == http::Reader::State::Done : r.status() == 431);
    }
  }
}
TEST(X_HTTP_form_text) {
  const auto f = http::parseForm("ssid=a%2Bb+c%26&password=%C3%BC%3D&empty=&bare");
  CHECK(f && *http::find(*f, "ssid") == "a+b c&" && *http::find(*f, "password") == "\xc3\xbc=" && http::find(*f, "empty")->empty() && http::find(*f, "bare"));
  for (const char* bad : {"a=%", "a=%4", "a=%4g", "a=1&a=2"}) CHECK(!http::parseForm(bad));
}
TEST(X_READ_6_screenshot_names) {
  for (const char* good : {"screenshot-0001.png", "screenshot-0015-20300102-1352-note-16-menu.png"}) CHECK(http::validScreenshotName(good));
  for (const std::string& bad : {std::string("screenshot-001.png"), std::string("screenshot-0001-.png"), std::string("screenshot-0001--a.png"), std::string("screenshot-0001a.png"),
                                 std::string("screenshot-0001-A.png"), std::string("../screenshot-0001.png"), "screenshot-0001-" + times("a", 60) + ".png", std::string("screenshot-.png")})
    CHECK(!http::validScreenshotName(bad));
}
TEST(X_random_input_for_every_parser) {
  support::Fuzz fuzz(2030);
  for (int i = 0; i < 60000; i++) if (const char* wrong = fuzz.round()) { std::printf("  round %d: %s\n", i, wrong); CHECK(false); break; }
}
