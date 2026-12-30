// What is on a card, found by reading alone. The library may repair things when it opens a card, so the self-test,
// which must not write to a card with the owner's notes, uses this instead.
#pragma once
#include "platform/platform.h"

namespace services {

struct CardLook {
  bool readable = false, fat32 = false;
  int entries = 0;             // files and folders in the top folder, without those a computer hides there
};
CardLook lookAtCard(platform::Card& card);

}  // namespace services
