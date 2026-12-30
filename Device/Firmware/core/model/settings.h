// Every choice of the Settings pages. What a new or reset Recorder starts with stands in `Settings` below (spec 3.7, D-27).
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace model {

enum class Face : uint8_t { Barlow, Mono, JetBrains, Atkinson };
enum class Size : uint8_t { Medium, Large };
enum class Margin : uint8_t { Normal, Small, None };
enum class Navigation : uint8_t { Top, Right, Left };
enum class Orientation : uint8_t { Portrait, Landscape, Down };
enum class Home : uint8_t { List, Hero };
enum class Theme : uint8_t { Pluck, Click, Soft };
enum class Style : uint8_t { Auto, Topography, Halftone, Constellation, Dither, Burst };
enum class TopicText : uint8_t { Few, Title, Off };
enum class SleepAfter : uint8_t { Min1, Min2, Min5, Sec30 };
enum class Language : uint8_t { English, German };
enum class Consent : uint8_t { Unasked, Yes, No };

// The defaults are the choices the owner made on the first Recorder, read from it on 2026-12-25 (tools/read_settings.py). One
// was left out on purpose: consent stays unasked, so that every new Recorder asks before anything is sent. A Recorder that
// has stored settings keeps them; only new names get a default.
struct Settings {
  Face face = Face::Barlow;
  Size size = Size::Large;
  Margin margin = Margin::None;
  bool capitals = false;          // labels in capitals; off: Title Case in English, normal spelling in German
  Navigation navigation = Navigation::Left;
  Orientation orientation = Orientation::Down;
  bool ring = false;
  Home home = Home::Hero;
  uint8_t volume = 40;           // 20 to 100 in steps of 20
  bool keys = true;
  Theme theme = Theme::Click;
  bool recordingSounds = true;
  Style style = Style::Auto;
  TopicText topicText = TopicText::Few;
  SleepAfter sleepAfter = SleepAfter::Min1;
  Consent consent = Consent::Unasked;
  bool wifiSync = true;
  Language language = Language::English;
  uint8_t station = 1;           // the second station is the default
  std::string perspective = "classic";

  std::string pack() const;      // name=value lines, so that a later version can add names
  static Settings unpack(std::string_view stored);  // names of older versions are ignored; damaged values fall back to the default
  int sleepSeconds() const;
};

}  // namespace model
