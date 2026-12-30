#include "tests/check.h"
#include "tests/device/kit.h"

using kit::Kit;

TEST(device_starts_to_home) {
  Kit k(12);
  k.d.printLog = std::getenv("LOG") != nullptr;
  CHECK(k.on());
  CHECK_EQ(k.value("place"), 0);
  CHECK_EQ(k.value("notes"), 12);
  CHECK_EQ(k.d.starts, 1);
  // REQ-ENC-6: the firmware itself says what it is.
  bool told = false;
  for (const auto& l : k.d.lines) told = told || (l.starts_with("[Start] version ") && l.ends_with(", MP3 encoder: not included"));
  CHECK(told);
  if (const char* out = std::getenv("SHOTS")) kit::savePicture(k.glass(), std::string(out) + "/start.png");
}
