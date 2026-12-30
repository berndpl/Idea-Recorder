// Insights as JSON, member for member as the app decodes them (spec 5.4). The card keeps the same text,
// so a note never needs a second format.
#pragma once
#include <optional>
#include <string>
#include <string_view>

#include "core/json/json.h"
#include "core/model/note.h"

namespace model {

bool valid(const Mark& mark);                              // the limits of `visualMark`
bool knownCategory(std::string_view category);
void write(json::Writer& w, const Insights& insights);     // leaves out a mark or actions the app would refuse
std::string toJson(const Insights& insights);
// The card, the web server and the screen all use this size.
constexpr size_t kInsightsBytes = 48 * 1024;
// Reads what is stored and what the provider sends. A missing required member or a wrong type gives nothing. A drawing
// outside its limits is left out alone, because the rest was paid for. Very long texts and lists are cut, so that
// writing the result again stays below kInsightsBytes.
std::optional<Insights> insightsFromJson(std::string_view text);

}  // namespace model
