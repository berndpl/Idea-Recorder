// Names of screenshots as the Ideas app expects them (spec 5.4): ^screenshot-[0-9]{4,20}(-[a-z0-9]+)*\.png$
#pragma once
#include <cstdint>
#include <string>
#include <string_view>

namespace model {

constexpr size_t kLongestScreenshotName = 63;
// screenshot-0042-20270105-0930-home.png. localTime is seconds since 1970 in the user's zone, or 0 if unknown.
// The label names the screen; whatever may not stand in a name becomes a hyphen.
std::string screenshotName(uint32_t counter, int64_t localTime, std::string_view label);
bool validScreenshotName(std::string_view name);

}  // namespace model
