// The Settings pages as data: which rows exist, what they show, and what Select changes (spec 3.7).
#pragma once
#include <string>
#include <vector>

#include "core/model/settings.h"
#include "core/ui/screens.h"

namespace app {

enum class Item : uint8_t {
  Text, Layout, Radio, Sound, Battery, Storage, Sleep, Connect, Privacy, DeleteAll,     // the main list, in order
  Font, Size, Margin, Capitals,
  Navigation, Orientation, Ring, Home,
  Volume, Keys, Theme, RecordingSounds,
  Style, TopicText, SleepAfter, SleepNow,
  Online, WifiSync, Reset, Demo,
};
enum class Sheet : uint8_t { Main, Text, Layout, Sound, Sleep, Privacy };

// What the rows show that is not a setting.
struct Facts {
  int battery = -1, storage = -1;       // percent, -1 unknown
  std::string brief;                    // a shorter word for the same, or empty
  std::string network;                  // joined, or why not; empty if never set up
  bool demo = false;                    // invented notes instead of the card's, until switched off or asleep
};

std::vector<Item> items(Sheet sheet, const model::Settings& s);
ui::Row row(Item item, const model::Settings& s, const Facts& f);
std::string_view title(Sheet sheet, model::Language l);
// The next value of a choice, wrapping. False for rows that are actions or open a page.
bool change(Item item, model::Settings& s);

// Lists that open on the back arrow show it as their first row too, so that something is always marked (D-31). `list.focus`
// counts as in the application: -1 is Back.
void withBack(ui::List& list, const model::Settings& s);

}  // namespace app
