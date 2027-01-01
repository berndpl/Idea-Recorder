#include "app/pages.h"

#include "core/text/text.h"
#include "core/ui/strings.h"

namespace app {

using namespace model;
using ui::S;
using ui::tr;

std::vector<Item> items(Sheet sheet, const Settings& s) {
  switch (sheet) {
    case Sheet::Main:
      return {Item::Style, Item::Text, Item::Layout, Item::Radio, Item::Sound, Item::Battery, Item::Storage, Item::Sleep,
              Item::Connect, Item::Privacy, Item::DeleteAll};
    case Sheet::Text: return {Item::Font, Item::Size, Item::Margin, Item::Capitals};
    case Sheet::Layout: return {Item::Navigation, Item::Orientation, Item::Ring, Item::Home};
    case Sheet::Sound: return {Item::Volume, Item::Keys, Item::Theme, Item::RecordingSounds};
    case Sheet::Privacy: return {Item::Online, Item::WifiSync, Item::Demo, Item::Reset};
    case Sheet::Sleep: break;
  }
  if (s.home == Home::Hero) return {Item::SleepAfter, Item::SleepNow};
  return {Item::TopicText, Item::SleepAfter, Item::SleepNow};
}

std::string_view title(Sheet sheet, Language l) {
  static const S names[] = {S::Settings, S::Text, S::Layout, S::Sound, S::Sleep, S::Privacy};
  return tr(names[int(sheet)], l);
}

ui::Row row(Item item, const Settings& s, const Facts& f) {
  static const S labels[] = {S::Text, S::Layout, S::Radio, S::Sound, S::Battery, S::Storage, S::Sleep, S::Connect, S::Privacy,
                             S::DeleteAll, S::Font, S::Size, S::Margin, S::Capitals, S::Navigation, S::Orientation, S::Ring, S::Home,
                             S::Volume, S::Keys, S::Theme, S::RecordingSounds, S::Style, S::TopicText,
                             S::SleepAfter, S::SleepNow, S::Online, S::WifiSync, S::Reset, S::Demo};
  static const S sizes[] = {S::Medium, S::Large}, margins[] = {S::Normal, S::Small, S::None}, navs[] = {S::Top, S::Right, S::Left},
                 turns[] = {S::Portrait, S::Landscape, S::Down}, homes[] = {S::List, S::Hero},
                 themes[] = {S::Pluck, S::Click, S::Soft},
                 styles[] = {S::Shuffle, S::Topography, S::Halftone, S::Constellation, S::Dither, S::Burst},
                 words[] = {S::Few, S::Title, S::Off}, times[] = {S::Min1, S::Min2, S::Min5, S::Sec30};
  const Language l = s.language;
  const auto up = [&](S t) { return ui::label(t, s); };
  const auto onOff = [&](bool on) { return up(on ? S::On : S::Off); };
  const auto percent = [](int n) { return n < 0 ? std::string() : std::to_string(n) + "%"; };
  ui::Row r;
  r.label = up(labels[int(item)]);
  // Solid values on the Text, Sound, Sleep and Privacy pages; lighter ones in the main list and on Layout (3.5).
  r.solid = item >= Item::Font && !(item >= Item::Navigation && item <= Item::Home) && item != Item::Style;
  switch (item) {
    case Item::Text:
    case Item::Font:
      switch (s.face) {
        case Face::Barlow: r.value = ui::cased("Barlow", s); break;
        case Face::Mono: r.value = ui::cased("Mono", s); break;
        case Face::JetBrains: r.value = ui::cased("JetBrains", s), r.brief = ui::cased("JetBr.", s); break;
        case Face::Atkinson: r.value = ui::cased("Atkinson", s), r.brief = ui::cased("Atkins.", s); break;
      }
      break;
    case Item::Layout:
    case Item::Navigation: r.value = up(navs[int(s.navigation)]); break;
    case Item::Sound:
    case Item::Volume: r.value = percent(s.volume); break;
    case Item::Battery: r.value = percent(f.battery); break;
    case Item::Storage: r.value = percent(f.storage); break;
    case Item::Connect: r.value = ui::named(f.network, s), r.brief = f.brief; break;
    case Item::Size: r.value = up(sizes[int(s.size)]); break;
    case Item::Margin: r.value = up(margins[int(s.margin)]); break;
    case Item::Capitals: r.value = onOff(s.capitals); break;
    case Item::Orientation: {
      static const char* const brief[] = {"Portr.", "Landsc.", ""};
      r.value = up(turns[int(s.orientation)]);
      if (l == Language::English) r.brief = ui::cased(brief[int(s.orientation)], s);
      break;
    }
    case Item::Ring: r.value = onOff(s.ring); break;
    case Item::Home: r.value = up(homes[int(s.home)]); break;
    case Item::Keys: r.value = onOff(s.keys); break;
    case Item::Theme: r.value = up(themes[int(s.theme)]); break;
    case Item::RecordingSounds: r.value = onOff(s.recordingSounds); break;
    case Item::Style: r.value = up(styles[int(s.style)]); break;
    case Item::TopicText: r.value = up(words[int(s.topicText)]); break;
    case Item::SleepAfter: {
      static const char* const brief[] = {"1 m", "2 m", "5 m", "30 s"};
      r.value = up(times[int(s.sleepAfter)]), r.brief = ui::cased(brief[int(s.sleepAfter)], s);
      break;
    }
    case Item::Online: r.value = onOff(s.consent == Consent::Yes); break;
    case Item::WifiSync: r.value = onOff(s.wifiSync); break;
    case Item::Demo: r.value = onOff(f.demo); break;
    case Item::Radio:
    case Item::Sleep:
    case Item::Privacy:
    case Item::DeleteAll:
    case Item::SleepNow:
    case Item::Reset: break;
  }
  return r;
}

bool change(Item item, Settings& s) {
  const auto next = [](auto& v, int count) { v = std::decay_t<decltype(v)>((int(v) + 1) % count); return true; };
  switch (item) {
    case Item::Font: return next(s.face, 4);
    case Item::Size: return next(s.size, 2);
    case Item::Margin: return next(s.margin, 3);
    case Item::Capitals: s.capitals = !s.capitals; return true;
    case Item::Navigation: return next(s.navigation, 3);
    case Item::Orientation: return next(s.orientation, 3);
    case Item::Ring: s.ring = !s.ring; return true;
    case Item::Home: return next(s.home, 2);
    case Item::Volume: s.volume = uint8_t(s.volume >= 100 ? 20 : s.volume + 20); return true;
    case Item::Keys: s.keys = !s.keys; return true;
    case Item::Theme: return next(s.theme, 3);
    case Item::RecordingSounds: s.recordingSounds = !s.recordingSounds; return true;
    case Item::Style: return next(s.style, 6);
    case Item::TopicText: return next(s.topicText, 3);
    case Item::SleepAfter: return next(s.sleepAfter, 4);
    case Item::WifiSync: s.wifiSync = !s.wifiSync; return true;
    default: return false;
  }
}

void withBack(ui::List& list, const Settings& s) {
  list.rows.insert(list.rows.begin(), {ui::label(S::Back, s), {}});
  list.focus++;
}

}  // namespace app
