// Walks through the states of spec 3.3 to 3.5 the way a hand does, and checks where each press leads.
#include "tests/check.h"
#include "tests/device/kit.h"

using kit::Kit;

namespace {
enum { Home, Explain, Note, Menu, Playing, Part = 6, Sheet, Battery, Storage, DeleteAll, Ask, Reset, ResetCard, ResetEnd, Connect, Radio, NoCard, Charge };

struct Tour {
  explicit Tour(Kit& kit, const char* n) : k(kit), name(n) {}
  void shot(const char* what) {
    k.settle();
    const char* out = std::getenv("SHOTS");
    char file[64];
    std::snprintf(file, sizeof file, "/%s-%02d-%s.png", name, ++count, what);
    if (out) kit::savePicture(k.glass(), out + std::string(file));
  }
  Kit& k;
  const char* name;
  int count = 0;
};

void walk(Kit& k, Tour t) {
  t.shot("home");
  k.other(); t.shot("home-note");
  CHECK_EQ(k.value("position"), 0);
  k.select(); t.shot("note");
  CHECK_EQ(k.value("place"), int(Note));
  k.select(); t.shot("note-2");
  CHECK_EQ(k.value("page"), 1);
  k.other(); t.shot("menu");
  CHECK_EQ(k.value("place"), int(Menu));
  k.other(); t.shot("menu-play");
  k.select(); k.d.run(1500); t.shot("playing");
  CHECK_EQ(k.value("place"), int(Playing));
  k.select(); k.d.run(500);
  CHECK_EQ(k.value("place"), int(Menu));
  for (const char* part : {"transcript", "topic", "insights", "category", "actions", "reflection"}) {
    k.other(), k.d.run(400), k.select(); t.shot(part);
    CHECK_EQ(k.value("place"), int(Part));
    k.other(); k.d.run(400);
    CHECK_EQ(k.value("place"), int(Menu));
  }
  k.other(500); t.shot("home-again");               // hold: Home with the note still selected
  CHECK_EQ(k.value("place"), int(Home));
  CHECK_EQ(k.value("position"), 0);
  k.twice(false); k.d.run(500);                      // double: one up, to Record
  CHECK_EQ(k.value("position"), -1);
  k.other(500); t.shot("settings");
  CHECK_EQ(k.value("place"), int(Sheet));
  k.other(), k.d.run(300);                           // Style, which changes in its row
  CHECK_EQ(k.value("focus"), 0);
  const char* pages[] = {"text", "layout", "", "sound", "battery", "storage", "sleep", "", "privacy", "delete-all"};
  for (int i = 0; i < 10; i++) {
    k.other(); k.d.run(300);
    CHECK_EQ(k.value("focus"), i + 1);
    if (!*pages[i]) continue;
    k.select(); t.shot(pages[i]);
    if (i == 5) k.other(), t.shot("card");
    if (i == 4 || i == 5) CHECK_EQ(k.value("place"), i == 4 ? int(Battery) : int(Storage));
    k.select(); k.d.run(300);
    CHECK_EQ(k.value("place"), int(Sheet));
    CHECK_EQ(k.value("sheet"), 0);
    CHECK_EQ(k.value("focus"), i + 1);
  }
  t.shot("settings-end");
  k.other(500); k.d.run(600);
  CHECK_EQ(k.value("place"), int(Home));
}
}  // namespace

TEST(device_tour_default) { Kit k(12); CHECK(k.on()); walk(k, Tour(k, "default")); }
TEST(device_tour_owner) { Kit k(12, kit::owner); CHECK(k.on()); walk(k, Tour(k, "owner")); }

TEST(device_record_and_undo) {
  Kit k(12);
  CHECK(k.on());
  Tour t(k, "record");
  k.d.button(false, true);                          // hold Select
  k.d.run(3000);
  t.shot("recording");
  CHECK_EQ(k.value("recording"), 1);
  k.d.press(true), k.d.run(1000), k.d.press(true);
  t.shot("moment");
  k.d.button(false, false);
  k.d.run(1500);
  t.shot("saved");
  CHECK_EQ(k.value("notes"), 13);
  CHECK_EQ(k.value("position"), -1);               // Record stays selected; the new note is the row below
  k.other(); k.d.run(600);
  CHECK_EQ(k.value("position"), 0);
  k.select(); t.shot("menu-without-text");
  CHECK_EQ(k.value("place"), int(Menu));
  k.twice(false), k.d.run(300);
  k.select(); k.d.run(1000);
  if (const char* out = std::getenv("SHOTS")) kit::savePicture(k.glass(), out + std::string("/record-undo.png"));
  k.select(); k.d.run(800);
  CHECK_EQ(k.value("notes"), 13);
  CHECK_EQ(k.value("position"), 0);
  k.select(), k.d.run(600), k.twice(false), k.d.run(300), k.select();
  k.d.run(4500);
  CHECK_EQ(k.value("notes"), 12);
}

TEST(device_sleeps_and_wakes) {
  Kit k(3);
  CHECK(k.on());
  Tour t(k, "sleep");
  CHECK(k.d.until([&] { return k.d.asleep(); }, 90 * 1000, 500));
  CHECK(k.d.nowMs() > 58 * 1000);
  t.shot("picture");
  k.d.run(3 * 3600 * 1000);
  CHECK(k.d.asleep());
  CHECK(k.d.starts >= 3);                           // hourly battery readings, unseen
  const int count = k.d.panel_.count;
  k.d.press(true);
  k.d.run(5000);
  CHECK(k.d.awake());
  CHECK(k.d.panel_.count > count);
  CHECK_EQ(k.value("place"), int(Home));
  t.shot("awake");
}

// With side navigation the margin is the same on all four sides: a full page begins and ends that far from the edge (D-43).
TEST(the_margin_is_the_same_on_all_sides) {
  constexpr int kEdge[] = {5, 2, 0};
  for (const auto margin : {model::Margin::Normal, model::Margin::Small, model::Margin::None})
    for (const auto size : {model::Size::Medium, model::Size::Large}) {
      Kit k(9, [&](model::Settings& s) { s.navigation = model::Navigation::Left, s.home = model::Home::Hero, s.size = size, s.margin = margin; });
      CHECK(k.on());
      k.d.run(3000);
      const auto dark = [&](int from, int to) {        // the first row or, backwards, the last with ink beside the column
        const gfx::Canvas c = k.glass();
        for (int y = from; y != to; y += from < to ? 1 : -1)
          for (int x = 60; x < 190; x++) if (c.black(x, y)) return y;
        return -1;
      };
      const auto shot = [&](const char* what) {
        if (const char* out = std::getenv("SHOTS")) kit::savePicture(k.glass(), std::string(out) + "/margin-" + std::to_string(int(margin)) + (size == model::Size::Large ? "-large-" : "-medium-") + what + ".png");
      };
      CHECK_EQ(dark(0, 200), kEdge[int(margin)]);      // Record is selected
      shot("home");
      k.twice(false), k.d.run(1500);                   // Settings, the last row, on the last page
      CHECK_EQ(199 - dark(199, 0), kEdge[int(margin)]);
      shot("last");
      k.select(), k.d.run(1500);
      CHECK_EQ(dark(0, 200), kEdge[int(margin)]);      // Back, the first row
      shot("settings");
    }
}

// Settings is the last row of Home, with any number of notes and in every layout; the shortcut works there too.
TEST(home_ends_with_settings) {
  for (const auto side : {model::Navigation::Top, model::Navigation::Left})
  for (const auto layout : {model::Home::List, model::Home::Hero})
    for (const auto size : {model::Size::Medium, model::Size::Large})
      for (const int notes : {0, 1, 2, 3, 5, 7, 8, 9}) {
        Kit k(notes, [&](model::Settings& s) { s.navigation = side, s.home = layout, s.size = size; });
        CHECK(k.on());
        const auto shot = [&](const char* what) {
          if (const char* out = std::getenv("SHOTS"))
            kit::savePicture(k.glass(), std::string(out) + (side == model::Navigation::Top ? "/top-" : "/left-") + (layout == model::Home::Hero ? "hero-" : "list-") + (size == model::Size::Large ? "large-" : "medium-") + std::to_string(notes) + "-" + what + ".png");
        };
        shot("start");
        k.twice(false), k.d.run(900);                  // from Record one up: the last row
        CHECK_EQ(k.value("position"), notes);
        k.d.run(1500);
        shot("focused");
        k.select(), k.d.run(900);
        CHECK_EQ(k.value("place"), int(Sheet));
        CHECK_EQ(k.value("sheet"), 0);
        k.other(700), k.d.run(900);                    // hold: Home
        CHECK_EQ(k.value("place"), int(Home));
        CHECK_EQ(k.value("position"), -1);
        k.twice(false), k.d.run(900), k.other(700), k.d.run(900);   // hold on the row itself: Settings as well
        CHECK_EQ(k.value("place"), int(Sheet));
      }
}
