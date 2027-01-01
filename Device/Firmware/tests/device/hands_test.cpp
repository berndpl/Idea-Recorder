// What the independent validator found with real hands: contacts that bounce, late presses, two things at once.
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdlib>
#include <cstring>

#include "core/ui/screens.h"
#include "tests/check.h"
#include "tests/device/kit.h"

using kit::Kit;

namespace {
void rows(Kit& k, int n) { for (int i = 0; i < n; i++) k.other(), k.d.run(300); }
size_t heard(Kit& k) { size_t n = 0; for (const auto& p : k.d.audio_.played) n += p.samples.size(); return n; }
void openSettings(Kit& k) { k.other(600), k.d.run(900); }
int64_t deleteNewest(Kit& k) {                       // from Home; returns when Undo became visible
  k.other(), k.d.run(600), k.select(), k.d.run(1500);
  k.other(), k.d.run(600), k.twice(false), k.d.run(300);
  CHECK(k.settle());
  const int before = k.d.panel_.count;
  k.select();
  CHECK(k.d.until([&] { return k.d.panel_.count > before; }, 3000, 1));
  CHECK_EQ(k.value("undo"), 1);
  return k.d.panel_.log.back().endMs;
}
}  // namespace

// Settings, Sleep, Sleep now, with the contact opening once more after the finger has left.
TEST(REQ_PWR_3_sleep_now_with_a_bouncing_contact) {
  for (int gap : {1, 5, 10, 20, 35}) {
    Kit k(5);
    CHECK(k.on());
    k.d.run(3000), openSettings(k), rows(k, 8), k.select(), k.d.run(1000), rows(k, 3);
    const bool pin = k.lower(true);
    k.d.button(pin, true, false), k.d.run(80), k.d.button(pin, false, false);
    k.d.run(gap), k.d.button(pin, true, false), k.d.run(1), k.d.button(pin, false, false);
    CHECK(k.d.until([&] { return k.d.asleep(); }, 15000));
  }
}

// Undo counts from the moment the finger lands (spec 2.5), however long it then stays.
namespace {
std::string words;
void listen(int, int, int, std::string_view t, const font::Face&) { words.append(t).append("|"); }
}  // namespace

TEST(hero_opens_the_list_at_the_recording_shown_in_the_widget) {
  auto notes = kit::notes(6);
  notes.front().title = "Door plan";
  Kit k(notes, [](model::Settings& s) {
    kit::owner(s);
    s.topicText = model::TopicText::Few;
  });
  words.clear();
  gfx::Canvas::observer = listen;
  CHECK(k.on());
  CHECK_EQ(k.value("position"), -1);
  CHECK(words.find("Picnic|") != words.npos);
  CHECK(words.find("Bread oven|") == words.npos);
  CHECK(words.find("Record|") == words.npos);

  words.clear();
  k.other(), k.d.run(1200);
  CHECK_EQ(k.value("position"), 0);
  CHECK(words.find("Door plan|") != words.npos);
  CHECK(words.find("Bread oven|") != words.npos);
  CHECK(words.find("Picnic|") == words.npos);

  words.clear();
  k.select(), k.d.run(1500);
  CHECK(words.find("Picnic|") != words.npos);
  gfx::Canvas::observer = nullptr;
  CHECK(k.value("place") != 0);
}

TEST(hero_sleep_and_wake_keep_the_picture_in_the_same_pixels) {
  for (const bool hasTopic : {false, true}) {
    auto notes = kit::notes(4);
    if (!hasTopic) notes.front().text.clear(), notes.front().insights = false;
    Kit k(notes, [](model::Settings& s) {
      kit::owner(s);
      s.style = model::Style::Constellation;
    });
    CHECK(k.on());
    const auto showHome = [&] {
      // Go past the development build notice, then return to the Hero page.
      k.other(), k.d.run(600), k.other(600);
      CHECK(k.settle());
      CHECK_EQ(k.value("position"), -1);
    };
    showHome();
    const auto before = k.glass();
    CHECK(k.d.until([&] { return k.d.asleep(); }, 200000));
    const auto sleeping = k.glass();
    k.d.press(true);
    CHECK(k.settle());
    CHECK(k.d.awake());
    showHome();
    const auto awake = k.glass();
    int ink = 0, changedOnSleep = 0, changedOnWake = 0;
    for (int y = 6; y < 169; y++)
      for (int x = 34; x < 193; x++) {
        const bool pixel = before.black(x, y);
        ink += pixel;
        changedOnSleep += pixel != sleeping.black(x, y);
        changedOnWake += pixel != awake.black(x, y);
      }
    CHECK(ink > 50);
    CHECK_EQ(changedOnSleep, 0);
    CHECK_EQ(changedOnWake, 0);
  }
}

TEST(recording_keeps_both_button_hints_visible) {
  for (const bool held : {false, true}) {
    Kit k(1, [](model::Settings& s) {
      kit::owner(s);
      s.style = model::Style::Constellation;
    });
    CHECK(k.on());
    words.clear();
    gfx::Canvas::observer = listen;
    if (held) k.d.button(k.lower(true), true);
    else k.select();
    CHECK(k.settle());
    gfx::Canvas::observer = nullptr;
    CHECK(words.find("Recording…|") != words.npos);
    CHECK(words.find("Picnic|") == words.npos);
    CHECK_EQ(k.value("recording"), 1);
    const auto screen = k.glass();
    CHECK(screen.black(10, 0) && !screen.black(10, 10));  // Select shape and white Stop symbol.
    CHECK(screen.black(10, 23) && screen.black(15, 43));  // Switch frame and tip of the flag.
    CHECK(screen.black(7, 47) && !screen.black(10, 47));  // Flagpole.
    k.d.run(2500);
    k.other();
    CHECK(k.settle());
    CHECK_EQ(k.value("moment"), 1);
    CHECK_EQ(k.value("recording"), 1);
    if (held) k.d.button(k.lower(true), false);
    else k.select();
    CHECK(k.settle());
    CHECK_EQ(k.value("notes"), 2);
    const auto saved = k.glass();
    ui::Context ctx;
    kit::owner(ctx.settings);
    ctx.settings.style = model::Style::Constellation;
    ui::Home expected;
    expected.recording = true;
    expected.visual.emplace();
    expected.visual->seed = 1;
    expected.visual->insights.title = expected.visual->insights.center = "Lighthouse door";
    expected.visual->insights.branches = {"Harbour", "Picnic", "Green door"};
    gfx::Canvas retained;
    ui::draw(retained, ctx, {}, expected);
    int ink = 0, changed = 0;
    for (int y = 21; y < 169; y++)
      for (int x = 34; x < 193; x++) {
        const bool pixel = screen.black(x, y);
        ink += pixel;
        changed += pixel != saved.black(x, y) || pixel != retained.black(x, y);
      }
    CHECK(ink > 30);
    CHECK_EQ(changed, 0);
  }
}

TEST(REQ_DEL_1_undo_pressed_in_time_and_released_late) {
  for (int hold : {80, 250, 1000}) {
    Kit k(6);
    CHECK(k.on());
    const int64_t shown = deleteNewest(k);
    k.d.run(shown + 1850 - k.d.nowMs()), k.select(hold), k.d.run(4000);
    CHECK_EQ(k.value("notes"), 6);
    CHECK_EQ(k.value("place"), 0);
    CHECK_EQ(k.value("recording"), 0);
  }
  Kit k(6);                                          // too late is still too late
  CHECK(k.on());
  deleteNewest(k);
  k.d.run(4000);
  CHECK_EQ(k.value("undo"), 0);
  CHECK_EQ(k.value("notes"), 5);
}

TEST(undo_switch_shows_a_checkmark_and_confirms_immediately) {
  Kit k(6, kit::owner);
  CHECK(k.on());
  deleteNewest(k);
  const auto screen = k.glass();
  CHECK(screen.black(10, 23));  // Switch frame.
  CHECK(screen.black(14, 41) && screen.black(9, 47));  // Ends of the checkmark.
  k.other();
  CHECK(k.d.until([&] { return k.value("undo") == 0; }, 1200, 5));
  CHECK_EQ(k.value("notes"), 5);
}

TEST(REQ_BTN_double_tap_on_an_action_then_records) {
  for (const bool remove : {false, true}) {            // Play; Delete, where the second press is Undo
    Kit k(6);
    CHECK(k.on());
    k.other(), k.d.run(600), k.select(), k.d.run(1500), k.other(), k.d.run(600);
    if (remove) k.twice(false), k.d.run(300);
    else rows(k, 1);
    k.twice(true), k.d.run(1500);
    CHECK_EQ(k.value("recording"), remove ? 0 : 1);
    CHECK_EQ(k.value("undo"), 0);
    if (!remove) k.d.run(1500), k.select();
    k.d.run(5000);
    CHECK_EQ(k.value("notes"), remove ? 6 : 7);
  }
}

// Delete all while a phone takes a long note over Bluetooth: the transfer ends, the notes go.
TEST(REQ_DEL_all_ends_a_running_bluetooth_transfer) {
  auto notes = kit::notes(6);
  notes[0].seconds = 600;
  Kit k(notes);
  CHECK(k.on());
  CHECK(k.phone(true));
  openSettings(k), rows(k, 11), k.select(), k.d.run(1000), k.other(), k.d.run(400);
  CHECK(k.phoneSends('M', "\x05\x02") && k.phoneSends('C', "\xAE\x01") && k.phoneSends('W', "\xAD" "get 6 0 pcm"));
  k.d.run(200);
  k.select();
  k.d.run(9000);
  CHECK_EQ(k.value("notes"), 0);
}

// Every write fails for a while during a recording. Once the card is well again the part appears by itself.
TEST(REQ_REC_10_failed_part_is_listed_when_the_card_works_again) {
  Kit k(3);
  CHECK(k.on());
  k.select(), k.d.run(8000);
  k.d.card_.writeErrors = true, k.d.run(4000);
  CHECK_EQ(k.value("notes"), 3);
  k.d.card_.writeErrors = false, k.d.run(5000);
  CHECK_EQ(k.value("notes"), 4);
}

// Versions until 2026-12-30 kept a weather place, a home server and what these had sent. No setting uses them now, but
// a Reset that keeps the notes must still erase them.
TEST(AC_PRV_5_reset_erases_what_older_versions_kept) {
  constexpr const char* kOld[] = {"forecast", "dashboard"};
  const auto withCard = [](Kit& k, const std::function<void(services::Library&)>& use) {
    bool done = false;
    sim::Device d([&](platform::Board& b) {
      auto library = services::makeLibrary(b);
      if (library->open() == services::CardState::Ready) use(*library), library->close(), done = true;
      b.power().sleep(0);
    });
    d.card_.image = k.d.card_.image;
    d.powerOn();
    CHECK(d.until([&] { return done; }, 60000));
    d.run(100);
    k.d.card_.image = d.card_.image;
  };
  Kit k(3);
  withCard(k, [&](services::Library& l) { for (const char* name : kOld) CHECK(l.saveBlob(name, "invented contents")); });
  k.d.store_.values["place"] = "52.52\n13.41\nHarbour", k.d.store_.values["dashboard"] = "house.local\n8080", k.d.store_.values["rest"] = "60 60 2";
  CHECK(k.on());
  k.d.run(3000), openSettings(k), rows(k, 10), k.select(), k.d.run(1000), rows(k, 4), k.select(), k.d.run(1000);
  rows(k, 1), k.select(), k.d.run(1000), k.select();
  CHECK(k.d.until([&] { return k.d.starts >= 2; }, 30000));
  k.d.run(8000);
  CHECK_EQ(k.value("notes"), 3);
  for (const char* name : {"place", "dashboard", "rest"}) CHECK(!k.d.store_.values.count(name));
  withCard(k, [&](services::Library& l) {
    std::string left;
    for (const char* name : kOld) CHECK(!l.loadBlob(name, left, 8192) || left.empty());
  });
}

TEST(REQ_WID_sleep_picture_is_drawn_once) {
  Kit k(3);
  CHECK(k.on());
  const int before = k.d.panel_.count;
  CHECK(k.d.until([&] { return k.d.asleep(); }, 200000));
  CHECK_EQ(int(k.d.panel_.count), before + 1);
  k.d.run(26 * 3600 * 1000);                         // the hourly battery readings leave it alone
  CHECK_EQ(int(k.d.panel_.count), before + 1);
}

// REQ-BTN-9: deaf for 0.5 s, and until both buttons were let go once.
TEST(REQ_BTN_9_hands_free_is_deaf_for_half_a_second) {
  const auto stops = [](int after) {
    Kit k(3);
    CHECK(k.on());
    k.select();
    CHECK(k.d.until([&] { return k.value("recording") == 1; }, 3000, 1));
    k.d.run(after), k.select(), k.d.run(1500);
    return k.value("recording") == 0;
  };
  CHECK(!stops(300) && !stops(480));
  CHECK(stops(510));
}
TEST(REQ_DEL_1_undo_ends_2_s_after_it_is_seen) {
  Kit k(6);
  CHECK(k.on());
  const int64_t shown = deleteNewest(k);
  CHECK(k.d.until([&] { return k.value("undo") == 0; }, 4000, 5));
  CHECK(k.d.nowMs() - shown >= 1990 && k.d.nowMs() - shown <= 2100);
}
TEST(REQ_UI_3_unread_warning_words_stay_visible) {
  Kit k(3);
  k.network("Harbour", "password1", true, "another-password");
  k.d.powerOn();
  k.d.run(3000), k.other();                          // "Development build" has the place until a press
  CHECK(k.d.until([&] { return k.value("problem") == 1; }, 60000, 10));
  k.d.run(15000);
  CHECK_EQ(k.value("problem"), 1);
}

// AC-PRV-8: the answer outlives a restart and a new key. The question returns after a removed key, or none given.
TEST(AC_PRV_8_the_answer_stays_and_the_question_returns_when_it_should) {
  const auto consent = [](Kit& k) { return model::Settings::unpack(k.d.store_.values["settings"]).consent; };
  const auto restart = [](Kit& k) { k.d.restartNow(); CHECK(k.d.until([&] { return k.value("place") == 0; }, 9000)); k.d.run(500); };
  // As an Ideas app writes it (spec 6.12); an empty one removes the key.
  const auto app = [](Kit& k, const std::string& key) {
    return k.phone(true) && k.phoneSends('W', "\xAF" "key\n" + key) && k.phone(false) && k.d.store_.values["key"] == key;
  };
  for (const bool yes : {true, false}) {
    Kit k(3);
    k.key("sk-invented-key-12345678");
    CHECK(k.on());
    CHECK(k.d.until([&] { return k.value("place") == 11; }, 10000));       // the question
    if (yes) k.other(), k.d.run(600);
    k.select(), k.d.run(1500);
    const auto given = yes ? model::Consent::Yes : model::Consent::No;
    CHECK(consent(k) == given);
    restart(k);
    CHECK(consent(k) == given && k.value("place") == 0);
    CHECK(app(k, "sk-invented-other-567890"));                         // a replaced key
    k.d.run(4000);
    CHECK(consent(k) == given && k.value("place") == 0);
    restart(k);
    CHECK(consent(k) == given && k.value("place") == 0);
    CHECK(app(k, ""));                                               // removed
    k.d.run(1000);
    CHECK(consent(k) == model::Consent::Unasked);
    CHECK(app(k, "sk-invented-third-901234"));
    k.d.run(4000), restart(k);
    CHECK(k.d.until([&] { return k.value("place") == 11; }, 10000));
    restart(k);                                                              // unanswered
    CHECK(k.d.until([&] { return k.value("place") == 11; }, 10000));
  }
}

// The press that changes Orientation bounces, or is the first of a double-tap: it still belongs to the button it was.
TEST(REQ_BTN_1_orientation_changes_roles_after_the_press) {
  const auto to = [](Kit& k) { k.other(600), k.d.run(900), rows(k, 3), k.select(), k.d.run(1000), rows(k, 2); };
  for (const int gap : {1, 10, 30}) {
    Kit k(3, [](model::Settings& s) { s.orientation = model::Orientation::Landscape; });
    CHECK(k.on());
    to(k);
    const int row = k.value("focus");
    const bool pin = k.lower(true);
    k.d.button(pin, true, false), k.d.run(80), k.d.button(pin, false, false), k.d.run(gap);
    k.d.button(pin, true, false), k.d.run(3), k.d.button(pin, false, false), k.d.run(1500);
    CHECK(model::Settings::unpack(k.d.store_.values["settings"]).orientation == model::Orientation::Down);
    CHECK_EQ(k.value("focus"), row);
    k.flip(), k.other(), k.d.run(600);               // and now the buttons have changed over
    CHECK_EQ(k.value("focus"), row + 1);
  }
  Kit k(3, [](model::Settings& s) { s.orientation = model::Orientation::Landscape; });
  CHECK(k.on());
  to(k), k.twice(true), k.d.run(1500);
  CHECK_EQ(k.value("recording"), 1);
}
TEST(REQ_BTN_double_tap_on_radio_then_records) {
  Kit k(3);
  k.network("Harbour", "password1");
  CHECK(k.on());
  k.d.run(6000), openSettings(k), rows(k, 4), k.twice(true), k.d.run(1500);
  CHECK_EQ(k.value("recording"), 1);
}
TEST(REQ_SND_4_computer_sounds_soon_after_it_is_steady) {
  Kit k(3);
  CHECK(k.on());
  k.d.run(3000);
  for (int i = 0; i < 3; i++) {
    const size_t before = heard(k);
    k.d.run(170 * i), k.d.computer = !k.d.computer;
    const int64_t t = k.d.nowMs();
    k.d.run(280);
    CHECK_EQ(heard(k), before);
    CHECK(k.d.until([&] { return heard(k) > before; }, 2000, 5));
    CHECK(k.d.nowMs() - t <= 800);
    k.d.run(2000);
  }
}
// The development image stays reachable over USB for 20 s after each start, also when a person sends it to sleep.
TEST(R_DEV_1_sleep_now_waits_for_the_first_20_seconds) {
  Kit k(3);
  k.options.awakeAtLeast = 20000;
  CHECK(k.on());
  openSettings(k), rows(k, 8), k.select(), k.d.run(700), rows(k, 3);
  CHECK(k.d.nowMs() < 15000);
  k.select();
  CHECK(k.d.until([&] { return k.d.asleep(); }, 30000, 50));
  CHECK(k.d.nowMs() >= 20000 && k.d.nowMs() < 24000);
}

// A computer attached while a charger is already at work takes the place of the charging dot at once (spec 3.6).
TEST(REQ_BAR_a_computer_replaces_the_charging_dot) {
  Kit k(3, [](model::Settings& s) { s.sleepAfter = model::SleepAfter::Min5; });
  CHECK(k.on());
  k.d.run(6000), k.other(80), k.d.run(1500);
  k.d.millivolts += 120, k.d.run(60000);
  const auto dot = k.glass();
  k.d.computer = true, k.d.run(4000);
  CHECK(std::memcmp(dot.data(), k.glass().data(), gfx::kBytes) != 0);
}

// The audio is still in use when the time for Undo is over: the wait has its word, then the result (spec 3.4).
namespace {
int stuckClient(Kit& k) {                            // asks for the sound of note 6 and never reads the answer
  const int client = ::socket(AF_INET, SOCK_STREAM, 0);
  sockaddr_in to{};
  to.sin_family = AF_INET, to.sin_port = htons(uint16_t(k.d.net_.localPort(80))), to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  const std::string ask = "GET /wav?num=6 HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n";
  CHECK(!::connect(client, reinterpret_cast<sockaddr*>(&to), sizeof to) && ::send(client, ask.data(), ask.size(), 0) > 0);
  return client;
}
}  // namespace
TEST(REQ_DEL_a_deletion_that_waits_says_so) {
  const auto said = [](const char* what) { return words.find(what) != words.npos; };
  for (const bool held : {false, true}) {
    auto notes = kit::notes(6);
    notes[0].seconds = 600;                          // more than the network keeps for a client that does not read
    Kit k(notes);
    if (held) k.network("Harbour", "password1");
    CHECK(k.on());
    int client = -1;
    if (held) {
      CHECK(k.d.until([&] { return k.d.net_.localPort(80) != 0; }, 10000, 100));
      client = stuckClient(k);
    }
    deleteNewest(k);
    words.clear(), gfx::Canvas::observer = listen;
    if (held) {
      CHECK(k.d.until([&] { return said("Deleting|"); }, 6000, 20));
      CHECK(!said("Deleted #6|"));
      ::close(client);
    }
    CHECK(k.d.until([&] { return said("Deleted #6|"); }, 6000, 20));
    CHECK_EQ(said("Deleting|"), held);
    gfx::Canvas::observer = nullptr;
  }
}
// Sleep now while a deletion still waits: the note is gone after waking as well.
TEST(REQ_DEL_a_waiting_deletion_ends_before_sleep) {
  auto notes = kit::notes(6);
  notes[0].seconds = 600;
  Kit k(notes);
  k.network("Harbour", "password1");
  CHECK(k.on());
  CHECK(k.d.until([&] { return k.d.net_.localPort(80) != 0; }, 10000, 100));
  const int client = stuckClient(k);
  deleteNewest(k);
  k.d.run(2300);
  CHECK_EQ(k.value("undo"), 1);                      // over, but the note is in use
  k.other(600), k.d.run(900);                        // from the note to Record
  openSettings(k), rows(k, 8), k.select(), k.d.run(700), rows(k, 3), k.select();
  CHECK(k.d.until([&] { return k.d.asleep(); }, 12000, 50));
  ::close(client);
  k.d.press(true), k.d.run(4000);
  CHECK(k.d.awake());
  CHECK_EQ(k.value("notes"), 5);
}

// A notice covers a new warning. Select still records until the warning has been shown (REQ-UI-3).
TEST(REQ_UI_3_a_notice_only_delays_the_words_of_a_problem) {
  for (const bool record : {false, true}) {          // the next press: Switch, or Select
    Kit k(3, [](model::Settings& s) { s.sleepAfter = model::SleepAfter::Min5; });
    k.network("Harbour", "password1");
    CHECK(k.on());
    k.d.run(6000), k.select(), k.d.run(700), k.select(), k.d.run(3000);
    CHECK_EQ(k.value("notes"), 3);                   // "No audio" stands now
    words.clear(), gfx::Canvas::observer = listen;
    k.d.wifi_.set({}), k.d.wifi_.drop(), k.d.run(40000);
    CHECK_EQ(k.value("problem"), 2);
    CHECK(words.find("wn Wi-Fi") == words.npos);
    if (record) {
      k.select(), k.d.run(1500);
      CHECK_EQ(k.value("recording"), 1);
    } else {
      k.other(), k.d.run(1500);
      CHECK_EQ(k.value("problem"), 1);               // the words
      k.d.run(11000);
      CHECK_EQ(k.value("problem"), 1);               // the unread warning stays in words
    }
    gfx::Canvas::observer = nullptr;
  }
}

// A note longer than the sleep time: after its end the device waits as after a press.
TEST(REQ_PWR_1_the_end_of_a_long_note_is_no_reason_to_sleep) {
  auto notes = kit::notes(3);
  notes[0].seconds = 90;
  Kit k(notes);
  CHECK(k.on());
  k.other(), k.d.run(600), k.select(), k.d.run(1500), k.other(), k.d.run(600), rows(k, 1), k.select(), k.d.run(1000);
  CHECK_EQ(k.value("place"), 4);
  CHECK(k.d.until([&] { return k.value("place") != 4; }, 100000, 100));
  k.d.run(40000);
  CHECK(k.d.awake() && k.value("place") == 3);
  CHECK(k.d.until([&] { return k.d.asleep(); }, 40000, 100));
}

// Counted, not measured: how long a day with 10 notes keeps the device awake. docs/REPORT.md turns it into days of battery.
TEST(AC_PWR_7_awake_time_of_a_day_with_10_notes) {
  Kit k(3);
  k.network("Harbour", "password1");
  CHECK(k.on());
  CHECK(k.d.until([&] { return k.d.asleep(); }, 200000, 100));
  const int64_t begin = k.d.nowMs();
  const int before = k.d.starts;
  int64_t awake = 0;
  const auto pass = [&](int64_t until) {
    while (k.d.nowMs() < until) {
      const int64_t t = k.d.nowMs();
      const bool asleep = k.d.asleep();
      k.d.run(asleep ? 1000 : 100);
      if (!asleep || !k.d.asleep()) awake += k.d.nowMs() - t;
    }
  };
  for (int i = 0; i < 10; i++) {
    pass(begin + (i * 2 + 1) * 3600 * 1000);
    k.d.press(true), pass(k.d.nowMs() + 4000);
    k.select(), pass(k.d.nowMs() + 30000), k.select();
  }
  pass(begin + 24 * 3600 * 1000);
  std::printf("  SIMULATED: awake %.1f minutes a day with 10 notes of 30 s, %d starts\n", double(awake) / 60000, k.d.starts - before);
  CHECK(awake < 30 * 60 * 1000);
}
// The battery page says "Estimating" in place of a curve until its readings span an hour.
TEST(REQ_PWR_9_estimating_until_an_hour_of_readings) {
  for (const int minutes : {52, 72}) {               // readings come every 10 minutes
    Kit k(0, [](model::Settings& s) { s.sleepAfter = model::SleepAfter::Min5; });
    CHECK(k.on());
    k.d.computer = true;
    k.d.run(int64_t(minutes) * 60000);
    k.other(), k.d.run(4000);                        // wakes it, or answers the notice
    k.other(700), k.d.run(900);
    for (int i = 0; i < 6; i++) k.other(), k.d.run(500);
    words.clear(), gfx::Canvas::observer = listen;
    k.select(), k.d.run(1500);
    gfx::Canvas::observer = nullptr;
    CHECK(words.find("Battery") != words.npos);
    CHECK_EQ(words.find("Estimating") != words.npos, minutes < 60);
  }
}
// A Recorder that never stored a setting: the picture is turned to Down, and the button uppermost in the hand is Select.
TEST(REQ_BTN_2_new_recorder_starts_turned) {
  Kit k(3);
  k.d.store_.values.erase("settings"), k.flip();
  CHECK(k.on());
  k.d.run(3000);
  CHECK(k.lower(true));                              // Select is the lower one on the board
  CHECK_EQ(k.value("position"), -1);
  k.other(), k.d.run(1500);
  CHECK_EQ(k.value("position"), 0);                  // from Record to the newest note
  if (std::getenv("SHOW")) kit::savePicture(k.glass(), std::string(std::getenv("SHOW")) + "/new.png");
  CHECK(k.d.store_.values.count("settings") == 0);   // looking around stores nothing
}

// Demo shows invented notes for a video, keeps a recording made meanwhile off the card, refuses Reset, and gives the owner's
// notes back when switched off.
TEST(demo_replaces_the_notes_until_switched_off) {
  Kit k(3);
  CHECK(k.on());
  CHECK_EQ(k.value("notes"), 3);
  const auto privacy = [&] { k.d.run(1000), openSettings(k), rows(k, 10), k.select(), k.d.run(1000), rows(k, 3); };
  privacy(), k.select(), k.d.run(1000);
  rows(k, 1), k.select(), k.d.run(1000);             // Reset is refused in Demo
  CHECK_EQ(k.value("place"), 7);
  k.other(600), k.d.run(1500);                        // Home, at Record
  CHECK(k.settle());
  CHECK_EQ(k.value("notes"), 8);
  k.select(), k.d.run(2500), k.select();
  CHECK(k.settle());
  CHECK_EQ(k.value("notes"), 9);
  privacy(), k.select(), k.d.run(1000);
  k.other(600), k.d.run(1500);
  CHECK(k.settle());
  CHECK_EQ(k.value("notes"), 3);
}

// Demo lasts through sleep, to film that too; a restart gives the owner's notes back.
TEST(demo_lasts_through_sleep_and_restarts_until_switched_off) {
  Kit k(3);
  CHECK(k.on());
  k.d.run(1000), openSettings(k), rows(k, 10), k.select(), k.d.run(1000), rows(k, 3), k.select(), k.d.run(1000);
  k.other(600), k.d.run(1500);
  CHECK(k.settle());
  CHECK_EQ(k.value("notes"), 8);
  k.select(), k.d.run(2500), k.select();             // a recording in Demo, kept through sleep
  CHECK(k.settle());
  k.d.run(5000), k.other(), k.d.run(600), k.select(), k.d.run(1500);   // its menu: Back, Play, Delete
  k.other(), k.d.run(600), k.other(), k.d.run(600), k.select(), k.d.run(500);
  CHECK_EQ(k.value("undo"), 1);                      // and so is what was deleted
  k.d.run(4000);
  k.other(600), k.d.run(1500), k.select(), k.d.run(2500), k.select();
  CHECK(k.settle());
  CHECK_EQ(k.value("notes"), 9);
  for (int nap = 0; nap < 2; nap++) {
    CHECK(k.d.until([&] { return k.d.asleep(); }, 200000));
    k.d.press(true), k.d.run(4000);
    CHECK(k.settle());
    CHECK(k.d.awake());
    CHECK_EQ(k.value("notes"), 9);
  }
  std::string sound;
  const auto played = heard(k);
  k.other(600), k.d.run(1500), k.other(), k.d.run(600), k.select(), k.d.run(1500), k.select(), k.d.run(4000);
  CHECK(heard(k) > played);                          // the newest Demo recording still plays
  k.d.restartNow(), k.d.run(4000);                   // a restart keeps Demo as it was
  CHECK(k.settle());
  CHECK_EQ(k.value("notes"), 9);
  k.d.run(1000), openSettings(k), rows(k, 10), k.select(), k.d.run(1000), rows(k, 3), k.select(), k.d.run(1000);
  k.other(600), k.d.run(1500);                        // switched off: the owner's notes
  CHECK(k.settle());
  CHECK_EQ(k.value("notes"), 3);
  k.d.restartNow(), k.d.run(4000);                   // and they stay after a restart
  CHECK(k.settle());
  CHECK_EQ(k.value("notes"), 3);
  k.d.run(1000), openSettings(k), rows(k, 10), k.select(), k.d.run(1000), rows(k, 3), k.select(), k.d.run(1000);
  k.other(600), k.d.run(1500);                        // on again: fresh invented notes, nothing kept from before
  CHECK(k.settle());
  CHECK_EQ(k.value("notes"), 8);
}
