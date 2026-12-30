// S4-09: the ages of spec 3.6 at their borders, and lengths.
#include "core/ui/format.h"
#include "tests/check.h"

namespace {
int64_t at(int y, int mo, int d, int h, int mi, int s = 0) {
  timing::Civil c;
  c.year = y, c.month = mo, c.day = d, c.hour = h, c.minute = mi, c.second = s;
  return timing::seconds(c);
}
std::string age(int64_t created, int64_t now, model::Language l = model::Language::English) { return ui::age(created, now, 12, l); }
}  // namespace

TEST(S4_09_ages_at_their_borders) {
  const int64_t now = at(2026, 6, 15, 12, 0), minute = 60, hour = 3600, day = 86400;
  const std::pair<int64_t, const char*> expected[] = {
      {0, "now"}, {59, "now"}, {minute, "1m"}, {hour - 1, "59m"}, {hour, "1h"}, {day - 1, "23h"}, {day, "1d"}, {4 * day, "4d"},
      {14 * day - 1, "13d"}, {14 * day, "2w"}, {365 * day - 1, "52w"}, {365 * day, "1y"}, {-90, "now"}};
  for (const auto& [ago, words] : expected) CHECK_EQ(age(now - ago, now), std::string(words));
  CHECK_EQ(age(now, now, model::Language::German), std::string("jetzt"));
  CHECK_EQ(age(0, now), std::string("#12"));           // recorded without a clock
  CHECK_EQ(age(now - day, 0), std::string("#12"));     // the clock was lost: nothing relative
}
TEST(S4_09_lengths) {
  CHECK_EQ(ui::duration(42), std::string("0:42"));
  CHECK_EQ(ui::duration(3599), std::string("59:59"));
  CHECK_EQ(ui::duration(3600), std::string("1:00:00"));
}
