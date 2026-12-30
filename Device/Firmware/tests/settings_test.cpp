#include "core/model/settings.h"
#include "core/ui/strings.h"
#include "tests/check.h"
using namespace model;
TEST(settings_survive_packing) {
  Settings s;
  s.face = Face::Atkinson, s.volume = 40, s.ring = false, s.consent = Consent::Yes, s.perspective = "decided-open";
  CHECK_EQ(Settings::unpack(s.pack()).pack(), s.pack());
}
TEST(AC_PRV_3_damaged_or_missing_choice_means_off) {
  CHECK(Settings::unpack("volume=40\n").consent == Consent::Unasked);
  CHECK(Settings::unpack("consent=7\n").consent == Consent::Unasked);
  CHECK(Settings::unpack("consent=1x\n").consent == Consent::Unasked);
  CHECK(Settings::unpack("volume=33\nstation=9\nface=-1\n\nx\n=").pack() == Settings().pack());
}
// Versions until 2026-12-30 had a choice of sleep pictures. Its lines are skipped, and every other choice stays.
TEST(settings_with_a_sleep_picture_of_an_older_version) {
  Settings s;
  s.face = Face::Atkinson, s.home = Home::List, s.volume = 40, s.consent = Consent::Yes, s.perspective = "decided-open";
  std::string old = s.pack();
  old.insert(old.find("style="), "widget=2\n");
  old.insert(old.find("perspective="), "page=week-1\n");
  CHECK_EQ(Settings::unpack(old).pack(), s.pack());
}
TEST(REQ_SET_capitals) {
  Settings s;
  CHECK(!Settings::unpack("size=0\n").capitals);      // stored before the setting existed: the default
  CHECK_EQ(ui::label(ui::S::FormattedText, s), std::string("Formatted Text"));
  CHECK_EQ(ui::label(ui::S::NotesCount, s), std::string("Notes"));
  CHECK_EQ(ui::named("my home net", s), std::string("my home net"));   // a name keeps its spelling
  s.language = model::Language::German;
  CHECK_EQ(ui::label(ui::S::DeleteAll, s), std::string("Alle löschen"));
  s.capitals = true;
  CHECK(Settings::unpack(s.pack()).capitals);
  CHECK_EQ(ui::label(ui::S::DeleteAll, s), std::string("ALLE LÖSCHEN"));
}
TEST(REQ_SET_defaults_are_the_owners_choices) {
  // Every value, so that no default changes unnoticed. Consent stays unasked (0).
  CHECK_EQ(Settings().pack(), "face=0\nsize=1\nmargin=2\ncapitals=0\nnavigation=2\norientation=2\nring=0\nhome=1\nvolume=40\nkeys=1\ntheme=1\nrecsounds=1\n"
                              "style=0\ntopictext=0\nsleep=0\nconsent=0\nwifisync=1\nlanguage=0\nstation=1\nperspective=classic\n");
  CHECK_EQ(Settings::unpack("size=0\norientation=0\n").pack().substr(0, 14), "face=0\nsize=0\n");   // a stored choice wins
}
