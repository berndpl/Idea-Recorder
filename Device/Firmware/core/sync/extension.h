// The settings extension (spec 6.12): what the app writes to the extra characteristic, checked and taken apart,
// and what it reads back. Storing is the caller's work.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>

#include "core/model/settings.h"
#include "core/time/zone.h"

namespace ext {

constexpr size_t kMaxWrite = 500;

bool validKey(std::string_view key);   // REQ-SET-3

enum class Setting : uint8_t { Unknown, Time, Zone, Language, Key };
struct Write {
  Setting what = Setting::Unknown;
  std::string name;                    // for the reply, cut to a safe length
  bool valid = false;
  bool remove = false;                 // the value was empty
  int64_t time = 0;
  timing::Zone zone;
  model::Language language = model::Language::English;
  std::string key;
};
Write parseWrite(std::string_view value);

enum class Outcome : uint8_t { Ok, Invalid, Unknown, Failed };
std::string reply(std::string_view name, Outcome outcome);

struct Overview {
  bool key = false, zone = false;
  model::Language language = model::Language::English;
};
std::string describe(const Overview& o);   // never the key or a part of it (X-EXT-4)

}  // namespace ext
