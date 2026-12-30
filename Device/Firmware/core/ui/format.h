// Dates, lengths and sizes as the screens show them.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>

#include "core/model/settings.h"
#include "core/time/zone.h"

namespace ui {

using timing::Civil, timing::civil;                               // of local seconds

// How long ago: now, 5m, 3h, 4d, 2w, 1y. Both times are UTC, so a zone or a change of the clock makes no difference.
// `now` 0 means that the clock was never set: then the note's number, as for a note without a time.
std::string age(int64_t created, int64_t now, uint32_t number, model::Language l);
std::string duration(uint32_t seconds);                           // 0:42, 1:02:03
std::string bytes(uint64_t n);                                    // 548 KB, 126 MB, 7.9 GB
std::string clockTime(int64_t local);                             // 13:04
std::string shortDate(int64_t local);                             // 12-22 23:40
std::string two(int n);
// The sign for a language: the country it is best known from, as on number plates and in domains (ja: JP), else its own code (fr: FR).
std::string languageSign(std::string_view code);

}  // namespace ui
